/**
 * @file live_captioner.h
 * @brief Real-time live captioning using VAD segmentation and Whisper ASR
 *
 * LiveCaptioner connects a lock-free ring buffer (for audio ingestion from any
 * thread) to a VAD-driven segmenter and a bounded, asynchronous Whisper ASR
 * worker. Partial captions are emitted at a configurable interval while speech
 * is ongoing; a Final caption is emitted at the end of each detected utterance.
 */

#pragma once

#ifdef ENABLE_WHISPER

    #include "audio/vad_segmenter.h"
    #include "audio/whisper_processor.h"
    #include "utils/ring_buffer.h"

    #include <atomic>
    #include <chrono>
    #include <condition_variable>
    #include <cstddef>
    #include <cstdint>
    #include <deque>
    #include <functional>
    #include <limits>
    #include <mutex>
    #include <string>
    #include <thread>
    #include <vector>

namespace ffvoice {

// ============================================================================
// Caption event types
// ============================================================================

/**
 * @brief Distinguishes mid-utterance (Partial) from end-of-utterance (Final)
 *        caption events.
 */
enum class CaptionEventType {
    Partial,  ///< Intermediate caption emitted while speech is ongoing
    Final     ///< Final caption emitted after end-of-speech detection
};

/**
 * @brief A single caption event delivered to the caller via CaptionCallback.
 */
struct CaptionEvent {
    CaptionEventType type;       ///< Partial or Final
    std::string text;            ///< Transcribed text (may be empty for short utterances)
    int64_t utterance_start_ms;  ///< Estimated utterance start (ms, from Whisper segments)
    int64_t utterance_end_ms;    ///< Estimated utterance end  (ms, from Whisper segments)
    float confidence;            ///< Mean segment confidence (0.0 for Partial; mean for Final)
    uint32_t utterance_id;       ///< Monotonically incrementing utterance counter
};

// ============================================================================
// Configuration
// ============================================================================

/**
 * @brief Configuration bundle for LiveCaptioner.
 *
 * All fields have sensible defaults for 48 kHz mono input with an English
 * Whisper tiny model.  Override as needed before passing to the constructor.
 */
struct LiveCaptionerConfig {
    /// Whisper ASR configuration (model path, language, threads, …)
    WhisperConfig whisper;

    /// VAD configuration; frame counts match LiveCaptioner's 100 ms worker batches.
    VADSegmenter::Config vad = [] {
        VADSegmenter::Config config;
        config.min_speech_frames = 3;   // about 300 ms
        config.min_silence_frames = 5;  // about 500 ms
        return config;
    }();

    /// Interval between Partial caption attempts while in speech (ms)
    int partial_interval_ms = 500;

    /// Minimum accumulated samples before a Partial is emitted
    size_t min_samples_for_partial = 16000;

    /// Ring buffer capacity in samples (default ≈ 3 s at 48 kHz)
    size_t ring_buffer_capacity = 144000;

    /// Maximum queued ASR jobs. In-flight inference is not included.
    size_t max_pending_inference_jobs = 2;

    /// Input audio sample rate (Hz)
    int sample_rate = 48000;

    /// Input audio channel count. The live path currently accepts mono only.
    int channels = 1;

    /**
     * @brief Optional VAD probability source.
     *
     * When set, the ingestion worker calls this function once per processing
     * batch to obtain a voice-activity probability in [0, 1].  When nullptr,
     * a built-in RMS-based estimator is used instead.
     */
    std::function<float()> vad_prob_source = nullptr;

    /// When true, Whisper's built-in progress messages are silenced.
    bool suppress_whisper_progress = true;

    /**
     * @brief Test-seam for the transcription back-end.
     *
     * When set, the inference worker calls this function instead of
     * WhisperProcessor::TranscribeBuffer.  Signature mirrors TranscribeBuffer:
     *   bool fn(const int16_t* samples, size_t count, vector<TranscriptionSegment>& out)
     *
     * This allows full unit-testing of LiveCaptioner without a real Whisper
     * model loaded.
     */
    std::function<bool(const int16_t*, size_t, std::vector<TranscriptionSegment>&)> transcribe_fn =
        nullptr;
};

// ============================================================================
// Callback alias
// ============================================================================

/**
 * @brief Callback type invoked from the inference worker on each caption event.
 *
 * @note The callback is called from the inference worker; it must be
 *       thread-safe and should return quickly.
 */
using CaptionCallback = std::function<void(const CaptionEvent&)>;

// ============================================================================
// LiveCaptioner class
// ============================================================================

/**
 * @brief Live captioning integration built on repeated Whisper inference.
 *
 * Typical usage:
 * @code
 * LiveCaptionerConfig cfg;
 * cfg.whisper.model_path = "/path/to/ggml-tiny.bin";
 * cfg.whisper.language   = "en";
 *
 * LiveCaptioner captioner(cfg);
 * captioner.SetCallback([](const CaptionEvent& ev) {
 *     std::cout << (ev.type == CaptionEventType::Final ? "[F] " : "[P] ")
 *               << ev.text << "\n";
 * });
 *
 * if (!captioner.Initialize()) { ... }
 * captioner.Start();
 *
 * // Feed audio from any thread:
 * captioner.FeedAudio(pcm, sample_count);
 *
 * captioner.Stop();  // Flushes pending Final caption
 * @endcode
 *
 * Threading model:
 * - FeedAudio() is the producer; it writes to a lock-free ring buffer and
 *   returns immediately — safe to call from a real-time audio callback.
 * - An ingestion worker drains the ring buffer and runs VAD without waiting
 *   for Whisper inference.
 * - A separate inference worker serialises all Whisper calls
 *   (whisper_context is not re-entrant) through a bounded queue.
 * - CaptionCallback is invoked from the inference worker.
 * - Partial events still re-transcribe the accumulated utterance. They are
 *   rolling hypotheses, not a streaming-decoder latency guarantee.
 */
class LiveCaptioner {
public:
    /**
     * @brief Construct a LiveCaptioner with the given configuration.
     * @param config Configuration parameters (copied internally).
     */
    explicit LiveCaptioner(const LiveCaptionerConfig& config);

    /**
     * @brief Destructor — calls Stop() if still running.
     */
    ~LiveCaptioner();

    // Non-copyable, non-movable (owns a thread and atomic state)
    LiveCaptioner(const LiveCaptioner&) = delete;
    LiveCaptioner& operator=(const LiveCaptioner&) = delete;

    /**
     * @brief Load the Whisper model and prepare internal state.
     *
     * Must be called before Start().  Skipped when transcribe_fn is set
     * (test-seam mode) — Initialize() still returns true in that case.
     *
     * @return true on success; false on failure (see GetLastError()).
     */
    bool Initialize();

    /**
     * @brief Register the callback invoked on each CaptionEvent.
     *
     * May be called before or after Initialize(), but must be called before
     * Start() to receive any events.
     *
     * @param callback Function called from the inference worker on each event.
     */
    void SetCallback(CaptionCallback callback);

    /**
     * @brief Start the ingestion and inference workers.
     *
     * Initialize() must have succeeded before calling Start().
     *
     * @return true if both workers were successfully launched.
     */
    bool Start();

    /**
     * @brief Stop both workers and flush accepted audio.
     *
     * Blocks until the input ring, VAD state, and queued inference jobs have
     * drained. Safe to call multiple times.
     */
    void Stop();

    /**
     * @brief Cancel the current utterance without blocking for in-flight ASR.
     *
     * Queued jobs are removed immediately, any in-flight result is suppressed,
     * and the ingestion worker resets VAD and discards audio already waiting in
     * the input ring. Audio producers should establish a clear boundary before
     * feeding the replacement utterance.
     */
    void CancelCurrentUtterance();

    /**
     * @brief Reset session IDs, buffers, and metrics while preserving the model.
     * @return false if either worker is still running or joinable.
     */
    bool Reset();

    /**
     * @brief Feed raw audio samples into the ring buffer.
     *
     * Lock-free and non-blocking — safe for real-time audio callbacks.
     * Returns the number of samples actually written; if the ring buffer is
     * full, the remaining samples are dropped and counted by
     * GetSamplesDropped().
     *
     * @param samples Pointer to int16_t PCM samples.
     * @param count   Number of samples (total, not per channel).
     * @return        Number of samples written (0..count).
     */
    size_t FeedAudio(const int16_t* samples, size_t count);

    /**
     * @brief Query whether live ingestion is currently running.
     * @return true between a successful Start() and Stop().
     */
    bool IsRunning() const;

    /**
     * @brief Return the last error message (empty string if no error).
     * @return Human-readable error description.
     */
    std::string GetLastError() const;

    /// Total samples offered through FeedAudio() during this instance's lifetime.
    uint64_t GetSamplesReceived() const;

    /// Samples rejected because the input ring buffer was full.
    uint64_t GetSamplesDropped() const;

    /// Samples discarded while applying utterance cancellation.
    uint64_t GetSamplesCancelled() const;

    /// Number of ASR jobs currently waiting behind any in-flight inference.
    size_t GetInferenceQueueDepth() const;

    /// Highest observed number of queued ASR jobs.
    size_t GetMaxInferenceQueueDepth() const;

    /// ASR jobs rejected because the bounded inference queue was full.
    uint64_t GetInferenceJobsDropped() const;

    /// Final ASR jobs rejected because the bounded inference queue was full.
    uint64_t GetFinalInferenceJobsDropped() const;

    /// Queued or completed ASR jobs suppressed by cancellation.
    uint64_t GetInferenceJobsCancelled() const;

    /// Duration of the most recently completed ASR inference.
    uint64_t GetLastInferenceTimeMs() const;

    /// Queue wait of the most recently started ASR job.
    uint64_t GetLastQueueWaitTimeMs() const;

    /// Highest observed ASR queue wait.
    uint64_t GetMaxQueueWaitTimeMs() const;

    /// Time from the latest final job enqueue to transcript readiness.
    uint64_t GetLastFinalLatencyMs() const;

private:
    // -------------------------------------------------------------------------
    // Internal helpers
    // -------------------------------------------------------------------------

    /**
     * @brief Worker thread entry point.
     */
    void WorkerLoop();

    /** @brief Serial inference worker entry point. */
    void InferenceLoop();

    struct InferenceJob {
        CaptionEventType type;
        std::vector<int16_t> samples;
        uint32_t utterance_id;
        uint64_t generation;
        std::chrono::steady_clock::time_point enqueued_at;
    };

    /** @brief Enqueue a bounded inference job without blocking audio ingestion. */
    bool EnqueueInference(InferenceJob job);

    /**
     * @brief Invoke the transcription back-end (test seam or real Whisper).
     * @param samples     PCM samples to transcribe.
     * @param num_samples Number of samples.
     * @param segments    Output transcription segments.
     * @return true on success.
     */
    bool Transcribe(const int16_t* samples, size_t num_samples,
                    std::vector<TranscriptionSegment>& segments);

    /**
     * @brief Compute the mean confidence across a segment list.
     * @param segments Non-empty segment vector.
     * @return Mean of segment confidences, or 0.0 if empty.
     */
    static float MeanConfidence(const std::vector<TranscriptionSegment>& segments);

    /**
     * @brief Concatenate segment texts into a single string.
     * @param segments Segment vector.
     * @return Joined text.
     */
    static std::string JoinText(const std::vector<TranscriptionSegment>& segments);

    // -------------------------------------------------------------------------
    // Data members
    // -------------------------------------------------------------------------

    LiveCaptionerConfig config_;  ///< Configuration (copy)
    std::string last_error_;      ///< Last error message
    bool initialized_ = false;    ///< True after Initialize() succeeds

    WhisperProcessor whisper_;         ///< Whisper ASR back-end
    VADSegmenter vad_;                 ///< VAD segmenter
    RingBuffer<int16_t> ring_buffer_;  ///< Lock-free SPSC ring buffer

    std::thread worker_thread_;                   ///< Audio ingestion / VAD worker
    std::thread inference_thread_;                ///< Serial Whisper inference worker
    std::atomic<bool> running_{false};            ///< Accepting and draining live input
    std::atomic<uint64_t> samples_received_{0};   ///< Samples offered by producers
    std::atomic<uint64_t> samples_dropped_{0};    ///< Samples rejected by a full ring
    std::atomic<uint64_t> samples_cancelled_{0};  ///< Samples discarded by cancellation

    std::mutex inference_mutex_;
    std::condition_variable inference_cv_;
    std::deque<InferenceJob> inference_queue_;
    bool inference_stopping_ = false;
    std::atomic<size_t> inference_queue_depth_{0};
    std::atomic<size_t> max_inference_queue_depth_{0};
    std::atomic<uint64_t> inference_jobs_dropped_{0};
    std::atomic<uint64_t> final_inference_jobs_dropped_{0};
    std::atomic<uint64_t> inference_jobs_cancelled_{0};
    std::atomic<uint64_t> last_inference_time_ms_{0};
    std::atomic<uint64_t> last_queue_wait_time_ms_{0};
    std::atomic<uint64_t> max_queue_wait_time_ms_{0};
    std::atomic<uint64_t> last_final_latency_ms_{0};

    CaptionCallback callback_;  ///< User-supplied caption callback

    // Worker-thread-local state (no mutex needed — only touched by worker)
    std::vector<int16_t> accumulation_buffer_;  ///< Accumulates samples during speech
    uint32_t utterance_id_ = 0;                 ///< ID currently owned by the VAD worker
    std::atomic<uint32_t> open_utterance_id_{0};
    std::atomic<uint64_t> generation_{0};
    uint64_t worker_generation_ = 0;
    std::atomic<bool> cancel_requested_{false};

    static constexpr uint32_t kNoPartialJob = std::numeric_limits<uint32_t>::max();
    std::atomic<uint32_t> partial_job_utterance_{kNoPartialJob};
};

}  // namespace ffvoice

#endif  // ENABLE_WHISPER
