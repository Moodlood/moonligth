#pragma once

#include <string>
#include <vector>
#include <mutex>

// Forward declarations — avoid pulling llama.h into every translation unit
struct llama_model;
struct llama_context;
struct llama_sampler;
struct llama_vocab;

struct ChatMessage {
    std::string role;
    std::string content;
};

class LlmEngine {
public:
    LlmEngine() = default;
    ~LlmEngine();

    // Load model from a GGUF file. Returns true on success.
    // nThreads: number of CPU threads for inference (keep low on weak CPUs)
    bool initialize(const std::string& modelPath, int nThreads = 2, bool useGpu = false);

    // Send a user message and get the assistant's reply.
    // Thread-safe (serializes calls via mutex).
    std::string chat(const std::string& userMessage, const std::string& systemPrompt);

    // Free all resources
    void shutdown();

    bool isReady() const { return m_model != nullptr; }

private:
    llama_model*   m_model   = nullptr;
    llama_context* m_ctx     = nullptr;
    llama_sampler* m_sampler = nullptr;
    const llama_vocab* m_vocab = nullptr;

    std::vector<ChatMessage> m_history;
    std::mutex m_mutex;  // serialize inference calls

    int m_nThreads = 2;

    // Helpers
    std::string formatPrompt(const std::string& systemPrompt,
                             const std::string& userMessage) const;
    std::string generate(const std::string& prompt);
};
