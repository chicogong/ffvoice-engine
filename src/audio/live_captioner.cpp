/**
 * @file live_captioner.cpp
 * @brief Implementation of real-time live captioning engine
 */

#ifdef ENABLE_WHISPER

    #include "audio/live_captioner.h"

    #include "utils/logger.h"

    #include <algorithm>
    #include <chrono>
    #include <cmath>
    #include <numeric>
    #include <thread>

namespace ffvoice {

namespace {

LiveCaptionerConfig NormalizeConfig(const LiveCaptionerConfig& input) {
    LiveCaptionerConfig normalized = input;
    normalized.whisper.input_sample_rate = normalized.sample_rate;
    normalized.whisper.print_progress = !normalized.suppress_whisper_progress;
    // VADSegmenter's standalone default is ten seconds at 48 kHz. Preserve
    // that duration when a LiveCaptioner caller changes only sample_rate.
    if (normalized.vad.max_segment_samples == 480000 && normalized.sample_rate > 0) {
        normalized.vad.max_segment_samples = static_cast<size_t>(normalized.sample_rate) * 10;
    }
    return normalized;
}

}  // namespace

// ============================================================================
// Construction / Destruction
// ============================================================================

LiveCaptioner::LiveCaptioner(const LiveCaptionerConfig& config)
    : config_(NormalizeConfig(config)),
      whisper_(config_.whisper),
      vad_(config_.vad),
      ring_buffer_(config_.ring_buffer_capacity) {
    // Pre-allocate accumulation buffer to avoid repeated allocations
    accumulation_buffer_.reserve(config_.vad.max_segment_samples);
}

LiveCaptioner::~LiveCaptioner() {
    Stop();
}

// ============================================================================
// Public API
// ============================================================================

bool LiveCaptioner::Initialize() {
    if (initialized_) {
        LOG_WARNING("LiveCaptioner: already initialized");
        return true;
    }

    if (config_.sample_rate < 8000 || config_.sample_rate > 192000) {
        last_error_ = "LiveCaptioner: sample_rate must be between 8000 and 192000 Hz";
        LOG_ERROR("%s", last_error_.c_str());
        return false;
    }
    if (config_.channels != 1) {
        last_error_ = "LiveCaptioner: only mono input is supported; downmix before FeedAudio()";
        LOG_ERROR("%s", last_error_.c_str());
        return false;
    }
    if (config_.partial_interval_ms <= 0 || config_.min_samples_for_partial == 0) {
        last_error_ = "LiveCaptioner: partial interval and minimum samples must be positive";
        LOG_ERROR("%s", last_error_.c_str());
        return false;
    }
    if (config_.max_pending_inference_jobs == 0) {
        last_error_ = "LiveCaptioner: max_pending_inference_jobs must be positive";
        LOG_ERROR("%s", last_error_.c_str());
        return false;
    }

    // If a test-seam transcription function is provided, skip loading the real
    // Whisper model — this allows unit testing without a model file.
    if (config_.transcribe_fn) {
        LOG_INFO("LiveCaptioner: using test-seam transcribe_fn, skipping model load");
        initialized_ = true;
        return true;
    }

    if (!whisper_.Initialize()) {
        last_error_ =
            "LiveCaptioner: WhisperProcessor initialization failed: " + whisper_.GetLastError();
        LOG_ERROR("%s", last_error_.c_str());
        return false;
    }

    initialized_ = true;
    LOG_INFO("LiveCaptioner: initialized (ring_buffer=%zu, partial_interval=%dms)",
             config_.ring_buffer_capacity, config_.partial_interval_ms);
    return true;
}

void LiveCaptioner::SetCallback(CaptionCallback callback) {
    callback_ = std::move(callback);
}

bool LiveCaptioner::Start() {
    if (!initialized_) {
        last_error_ = "LiveCaptioner: Start() called before Initialize()";
        LOG_ERROR("%s", last_error_.c_str());
        return false;
    }

    if (running_.load(std::memory_order_acquire)) {
        LOG_WARNING("LiveCaptioner: already running");
        return true;
    }

    {
        std::lock_guard<std::mutex> lock(inference_mutex_);
        inference_stopping_ = false;
    }
    worker_generation_ = generation_.load(std::memory_order_acquire);
    running_.store(true, std::memory_order_release);
    inference_thread_ = std::thread(&LiveCaptioner::InferenceLoop, this);
    worker_thread_ = std::thread(&LiveCaptioner::WorkerLoop, this);

    LOG_INFO("LiveCaptioner: ingestion and inference workers started");
    return true;
}

void LiveCaptioner::Stop() {
    const bool was_running = running_.exchange(false, std::memory_order_acq_rel);
    if (!was_running && !worker_thread_.joinable() && !inference_thread_.joinable()) {
        return;
    }

    const auto caller_id = std::this_thread::get_id();
    if (worker_thread_.joinable() && worker_thread_.get_id() != caller_id) {
        worker_thread_.join();
    }

    {
        std::lock_guard<std::mutex> lock(inference_mutex_);
        inference_stopping_ = true;
    }
    inference_cv_.notify_all();
    if (inference_thread_.joinable() && inference_thread_.get_id() != caller_id) {
        inference_thread_.join();
    }

    LOG_INFO("LiveCaptioner: stopped");
}

void LiveCaptioner::CancelCurrentUtterance() {
    generation_.fetch_add(1, std::memory_order_acq_rel);
    whisper_.RequestAbort();
    cancel_requested_.store(true, std::memory_order_release);
    partial_job_utterance_.store(kNoPartialJob, std::memory_order_release);

    size_t cancelled = 0;
    {
        std::lock_guard<std::mutex> lock(inference_mutex_);
        cancelled = inference_queue_.size();
        inference_queue_.clear();
        inference_queue_depth_.store(0, std::memory_order_relaxed);
    }
    inference_jobs_cancelled_.fetch_add(cancelled, std::memory_order_relaxed);
    inference_cv_.notify_all();
}

bool LiveCaptioner::Reset() {
    if (running_.load(std::memory_order_acquire) || worker_thread_.joinable() ||
        inference_thread_.joinable()) {
        last_error_ = "LiveCaptioner: Reset() requires stopped and joined workers";
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(inference_mutex_);
        inference_queue_.clear();
        inference_stopping_ = false;
    }
    ring_buffer_.clear();
    vad_.Reset();
    accumulation_buffer_.clear();
    utterance_id_ = 0;
    open_utterance_id_.store(0, std::memory_order_relaxed);
    worker_generation_ = generation_.fetch_add(1, std::memory_order_acq_rel) + 1;
    cancel_requested_.store(false, std::memory_order_relaxed);
    partial_job_utterance_.store(kNoPartialJob, std::memory_order_relaxed);
    whisper_.ResetAbort();

    samples_received_.store(0, std::memory_order_relaxed);
    samples_dropped_.store(0, std::memory_order_relaxed);
    samples_cancelled_.store(0, std::memory_order_relaxed);
    inference_queue_depth_.store(0, std::memory_order_relaxed);
    max_inference_queue_depth_.store(0, std::memory_order_relaxed);
    inference_jobs_dropped_.store(0, std::memory_order_relaxed);
    final_inference_jobs_dropped_.store(0, std::memory_order_relaxed);
    inference_jobs_cancelled_.store(0, std::memory_order_relaxed);
    last_inference_time_ms_.store(0, std::memory_order_relaxed);
    last_queue_wait_time_ms_.store(0, std::memory_order_relaxed);
    max_queue_wait_time_ms_.store(0, std::memory_order_relaxed);
    last_final_latency_ms_.store(0, std::memory_order_relaxed);
    last_error_.clear();
    return true;
}

size_t LiveCaptioner::FeedAudio(const int16_t* samples, size_t count) {
    if (!samples || count == 0) {
        return 0;
    }
    samples_received_.fetch_add(count, std::memory_order_relaxed);
    size_t written = ring_buffer_.push_bulk(samples, count);
    samples_dropped_.fetch_add(count - written, std::memory_order_relaxed);
    return written;
}

bool LiveCaptioner::IsRunning() const {
    return running_.load(std::memory_order_acquire);
}

std::string LiveCaptioner::GetLastError() const {
    return last_error_;
}

uint64_t LiveCaptioner::GetSamplesReceived() const {
    return samples_received_.load(std::memory_order_relaxed);
}

uint64_t LiveCaptioner::GetSamplesDropped() const {
    return samples_dropped_.load(std::memory_order_relaxed);
}

uint64_t LiveCaptioner::GetSamplesCancelled() const {
    return samples_cancelled_.load(std::memory_order_relaxed);
}

size_t LiveCaptioner::GetInferenceQueueDepth() const {
    return inference_queue_depth_.load(std::memory_order_relaxed);
}

size_t LiveCaptioner::GetMaxInferenceQueueDepth() const {
    return max_inference_queue_depth_.load(std::memory_order_relaxed);
}

uint64_t LiveCaptioner::GetInferenceJobsDropped() const {
    return inference_jobs_dropped_.load(std::memory_order_relaxed);
}

uint64_t LiveCaptioner::GetFinalInferenceJobsDropped() const {
    return final_inference_jobs_dropped_.load(std::memory_order_relaxed);
}

uint64_t LiveCaptioner::GetInferenceJobsCancelled() const {
    return inference_jobs_cancelled_.load(std::memory_order_relaxed);
}

uint64_t LiveCaptioner::GetLastInferenceTimeMs() const {
    return last_inference_time_ms_.load(std::memory_order_relaxed);
}

uint64_t LiveCaptioner::GetLastQueueWaitTimeMs() const {
    return last_queue_wait_time_ms_.load(std::memory_order_relaxed);
}

uint64_t LiveCaptioner::GetMaxQueueWaitTimeMs() const {
    return max_queue_wait_time_ms_.load(std::memory_order_relaxed);
}

uint64_t LiveCaptioner::GetLastFinalLatencyMs() const {
    return last_final_latency_ms_.load(std::memory_order_relaxed);
}

// ============================================================================
// Worker thread
// ============================================================================

void LiveCaptioner::WorkerLoop() {
    // Keep VAD policy timing stable across every supported input sample rate.
    const size_t batch_size = std::max<size_t>(1, static_cast<size_t>(config_.sample_rate) / 10);
    std::vector<int16_t> batch(batch_size);

    auto last_partial_time = std::chrono::steady_clock::now();

    // Build the VAD on_segment callback.  This closure is called from within
    // ProcessFrame() (on the worker thread) whenever end-of-speech is detected.
    auto on_segment = [this](const int16_t* seg_samples, size_t seg_count) {
        InferenceJob job{CaptionEventType::Final,
                         std::vector<int16_t>(seg_samples, seg_samples + seg_count),
                         utterance_id_,
                         worker_generation_,
                         {}};

        ++utterance_id_;
        open_utterance_id_.store(utterance_id_, std::memory_order_release);
        EnqueueInference(std::move(job));

        // Clear the worker-local accumulation buffer for the next utterance
        accumulation_buffer_.clear();
    };

    while (running_.load(std::memory_order_acquire) || !ring_buffer_.empty()) {
        if (cancel_requested_.exchange(false, std::memory_order_acq_rel)) {
            size_t discarded = 0;
            while (!ring_buffer_.empty()) {
                discarded += ring_buffer_.pop_bulk(batch.data(), batch_size);
            }
            samples_cancelled_.fetch_add(discarded, std::memory_order_relaxed);
            vad_.Reset();
            accumulation_buffer_.clear();
            ++utterance_id_;
            open_utterance_id_.store(utterance_id_, std::memory_order_release);
            worker_generation_ = generation_.load(std::memory_order_acquire);
        }

        size_t n = ring_buffer_.pop_bulk(batch.data(), batch_size);

        if (n == 0) {
            // Nothing in the ring; yield to avoid a tight spin
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }

        // ----------------------------------------------------------------
        // Compute VAD probability for this batch
        // ----------------------------------------------------------------
        float vad_prob = 0.0f;
        if (config_.vad_prob_source) {
            vad_prob = config_.vad_prob_source();
        } else {
            // Built-in RMS estimator: map RMS → [0, 1] with a 3000-count knee
            double sum_sq = 0.0;
            for (size_t i = 0; i < n; ++i) {
                double s = static_cast<double>(batch[i]);
                sum_sq += s * s;
            }
            float rms = static_cast<float>(std::sqrt(sum_sq / static_cast<double>(n)));
            vad_prob = std::clamp(rms / 3000.0f, 0.0f, 1.0f);
        }

        // ----------------------------------------------------------------
        // Feed samples into the VAD segmenter
        // ----------------------------------------------------------------
        vad_.ProcessFrame(batch.data(), n, vad_prob, on_segment);

        // ----------------------------------------------------------------
        // Accumulate samples while in speech (worker-local, no mutex)
        // ----------------------------------------------------------------
        if (vad_.IsInSpeech()) {
            accumulation_buffer_.insert(accumulation_buffer_.end(), batch.data(), batch.data() + n);
        }

        // ----------------------------------------------------------------
        // Partial caption emission
        // ----------------------------------------------------------------
        auto now = std::chrono::steady_clock::now();
        auto elapsed_ms =
            std::chrono::duration_cast<std::chrono::milliseconds>(now - last_partial_time).count();

        if (vad_.IsInSpeech() &&
            elapsed_ms >= static_cast<long long>(config_.partial_interval_ms) &&
            accumulation_buffer_.size() >= config_.min_samples_for_partial &&
            partial_job_utterance_.load(std::memory_order_acquire) == kNoPartialJob) {
            last_partial_time = now;
            EnqueueInference({CaptionEventType::Partial,
                              accumulation_buffer_,
                              utterance_id_,
                              worker_generation_,
                              {}});
        }
    }

    // No new producer writes are expected after Stop(). Drain-before-flush
    // guarantees that accepted audio reaches VAD before the final is queued.
    vad_.Flush(on_segment);

    LOG_INFO("LiveCaptioner: ingestion worker exiting");
}

// ============================================================================
// Inference queue / worker
// ============================================================================

bool LiveCaptioner::EnqueueInference(InferenceJob job) {
    const bool is_partial = job.type == CaptionEventType::Partial;
    if (is_partial) {
        uint32_t expected = kNoPartialJob;
        if (!partial_job_utterance_.compare_exchange_strong(expected, job.utterance_id,
                                                            std::memory_order_acq_rel)) {
            return false;
        }
    }

    std::lock_guard<std::mutex> lock(inference_mutex_);

    if (job.generation != generation_.load(std::memory_order_acquire)) {
        inference_jobs_cancelled_.fetch_add(1, std::memory_order_relaxed);
        if (is_partial) {
            uint32_t expected = job.utterance_id;
            partial_job_utterance_.compare_exchange_strong(expected, kNoPartialJob,
                                                           std::memory_order_acq_rel);
        }
        return false;
    }

    if (!is_partial) {
        // A final supersedes a queued rolling hypothesis for the same utterance.
        auto it = std::find_if(inference_queue_.begin(), inference_queue_.end(),
                               [&job](const InferenceJob& queued) {
                                   return queued.type == CaptionEventType::Partial &&
                                          queued.utterance_id == job.utterance_id;
                               });
        if (it != inference_queue_.end()) {
            inference_queue_.erase(it);
            uint32_t expected = job.utterance_id;
            partial_job_utterance_.compare_exchange_strong(expected, kNoPartialJob,
                                                           std::memory_order_acq_rel);
        }
    }

    if (inference_queue_.size() >= config_.max_pending_inference_jobs) {
        inference_jobs_dropped_.fetch_add(1, std::memory_order_relaxed);
        if (!is_partial) {
            final_inference_jobs_dropped_.fetch_add(1, std::memory_order_relaxed);
        }
        if (is_partial) {
            uint32_t expected = job.utterance_id;
            partial_job_utterance_.compare_exchange_strong(expected, kNoPartialJob,
                                                           std::memory_order_acq_rel);
        }
        return false;
    }

    job.enqueued_at = std::chrono::steady_clock::now();
    if (is_partial) {
        inference_queue_.push_back(std::move(job));
    } else {
        // Finals bypass rolling partials but preserve FIFO order with earlier
        // finals, so utterance callbacks remain monotonic.
        auto first_partial = std::find_if(
            inference_queue_.begin(), inference_queue_.end(),
            [](const InferenceJob& queued) { return queued.type == CaptionEventType::Partial; });
        inference_queue_.insert(first_partial, std::move(job));
    }

    const size_t depth = inference_queue_.size();
    inference_queue_depth_.store(depth, std::memory_order_relaxed);
    size_t prior_max = max_inference_queue_depth_.load(std::memory_order_relaxed);
    while (depth > prior_max && !max_inference_queue_depth_.compare_exchange_weak(
                                    prior_max, depth, std::memory_order_relaxed)) {
    }
    inference_cv_.notify_one();
    return true;
}

void LiveCaptioner::InferenceLoop() {
    while (true) {
        InferenceJob job;
        {
            std::unique_lock<std::mutex> lock(inference_mutex_);
            inference_cv_.wait(
                lock, [this]() { return inference_stopping_ || !inference_queue_.empty(); });
            if (inference_queue_.empty()) {
                if (inference_stopping_) {
                    break;
                }
                continue;
            }
            job = std::move(inference_queue_.front());
            inference_queue_.pop_front();
            inference_queue_depth_.store(inference_queue_.size(), std::memory_order_relaxed);
        }

        const auto started = std::chrono::steady_clock::now();
        const auto queue_wait =
            std::chrono::duration_cast<std::chrono::milliseconds>(started - job.enqueued_at)
                .count();
        const uint64_t queue_wait_ms = static_cast<uint64_t>(std::max<int64_t>(0, queue_wait));
        last_queue_wait_time_ms_.store(queue_wait_ms, std::memory_order_relaxed);
        uint64_t prior_max_wait = max_queue_wait_time_ms_.load(std::memory_order_relaxed);
        while (queue_wait_ms > prior_max_wait &&
               !max_queue_wait_time_ms_.compare_exchange_weak(prior_max_wait, queue_wait_ms,
                                                              std::memory_order_relaxed)) {
        }

        // Clear a request left by an older generation, then check the job again.
        // A cancellation racing after ResetAbort() is either caught by this
        // generation check or by whisper.cpp while inference is running.
        whisper_.ResetAbort();
        const bool cancelled_before_inference =
            job.generation != generation_.load(std::memory_order_acquire);
        std::vector<TranscriptionSegment> segments;
        const bool ok = cancelled_before_inference
                            ? false
                            : Transcribe(job.samples.data(), job.samples.size(), segments);
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() - started)
                                 .count();
        last_inference_time_ms_.store(static_cast<uint64_t>(std::max<int64_t>(0, elapsed)),
                                      std::memory_order_relaxed);

        const bool cancelled_generation =
            cancelled_before_inference ||
            job.generation != generation_.load(std::memory_order_acquire);
        const bool stale_partial =
            job.type == CaptionEventType::Partial &&
            job.utterance_id != open_utterance_id_.load(std::memory_order_acquire);
        if (cancelled_generation) {
            inference_jobs_cancelled_.fetch_add(1, std::memory_order_relaxed);
        }
        if (job.type == CaptionEventType::Final && !cancelled_generation) {
            const auto final_latency = std::chrono::duration_cast<std::chrono::milliseconds>(
                                           std::chrono::steady_clock::now() - job.enqueued_at)
                                           .count();
            last_final_latency_ms_.store(static_cast<uint64_t>(std::max<int64_t>(0, final_latency)),
                                         std::memory_order_relaxed);
        }
        if (callback_ && !cancelled_generation && !stale_partial) {
            CaptionEvent event;
            event.type = job.type;
            event.utterance_id = job.utterance_id;
            event.confidence =
                job.type == CaptionEventType::Final && ok ? MeanConfidence(segments) : 0.0f;
            event.text = ok ? JoinText(segments) : "";
            event.utterance_start_ms = (!ok || segments.empty()) ? 0 : segments.front().start_ms;
            event.utterance_end_ms = (!ok || segments.empty()) ? 0 : segments.back().end_ms;
            callback_(event);
        }

        if (job.type == CaptionEventType::Partial) {
            uint32_t expected = job.utterance_id;
            partial_job_utterance_.compare_exchange_strong(expected, kNoPartialJob,
                                                           std::memory_order_acq_rel);
        }
    }

    LOG_INFO("LiveCaptioner: inference worker exiting");
}

// ============================================================================
// Private helpers
// ============================================================================

bool LiveCaptioner::Transcribe(const int16_t* samples, size_t num_samples,
                               std::vector<TranscriptionSegment>& segments) {
    if (config_.transcribe_fn) {
        return config_.transcribe_fn(samples, num_samples, segments);
    }
    return whisper_.TranscribeBuffer(samples, num_samples, segments);
}

float LiveCaptioner::MeanConfidence(const std::vector<TranscriptionSegment>& segments) {
    if (segments.empty()) {
        return 0.0f;
    }
    float sum = 0.0f;
    for (const auto& seg : segments) {
        sum += seg.confidence;
    }
    return sum / static_cast<float>(segments.size());
}

std::string LiveCaptioner::JoinText(const std::vector<TranscriptionSegment>& segments) {
    std::string result;
    for (const auto& seg : segments) {
        if (!result.empty() && !seg.text.empty() && seg.text.front() != ' ') {
            result += ' ';
        }
        result += seg.text;
    }
    return result;
}

}  // namespace ffvoice

#endif  // ENABLE_WHISPER
