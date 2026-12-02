#include "LlmEngine.h"
#include <iostream>
#include <sstream>
#include <algorithm>

#include "llama.h"

// ─── Lifecycle ───────────────────────────────────────────────────────────────

LlmEngine::~LlmEngine() {
    shutdown();
}

bool LlmEngine::initialize(const std::string& modelPath, int nThreads, bool useGpu) {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (m_model) {
        std::cerr << "[LLM] Already initialized." << std::endl;
        return true;
    }

    m_nThreads = nThreads;

    // Backend init (once per process)
    llama_backend_init();

    // Load model
    llama_model_params mparams = llama_model_default_params();
    mparams.n_gpu_layers = useGpu ? 99 : 0;

    std::cout << "[LLM] Loading model from: " << modelPath << " ..." << std::endl;
    m_model = llama_model_load_from_file(modelPath.c_str(), mparams);
    if (!m_model) {
        std::cerr << "[LLM] Failed to load model: " << modelPath << std::endl;
        return false;
    }

    m_vocab = llama_model_get_vocab(m_model);

    // Create context
    llama_context_params cparams = llama_context_default_params();
    cparams.n_ctx        = 2048;       // small context — enough for voice assistant
    cparams.n_batch      = 512;        // prompt batch size
    cparams.n_threads       = m_nThreads;
    cparams.n_threads_batch = m_nThreads;
    cparams.flash_attn_type = LLAMA_FLASH_ATTN_TYPE_DISABLED;  // CPU-only, skip flash attention

    m_ctx = llama_init_from_model(m_model, cparams);
    if (!m_ctx) {
        std::cerr << "[LLM] Failed to create context." << std::endl;
        llama_model_free(m_model);
        m_model = nullptr;
        return false;
    }

    // ── Create sampler chain ─────────────────────────────────────────────
    llama_sampler_chain_params sparams = llama_sampler_chain_default_params();
    m_sampler = llama_sampler_chain_init(sparams);

    // Temperature 0.3 + top-p 0.8 + top-k 40 → deterministic, structured output from small models
    llama_sampler_chain_add(m_sampler, llama_sampler_init_top_k(40));
    llama_sampler_chain_add(m_sampler, llama_sampler_init_top_p(0.8f, 1));
    llama_sampler_chain_add(m_sampler, llama_sampler_init_min_p(0.05f, 1));
    llama_sampler_chain_add(m_sampler, llama_sampler_init_temp(0.3f));
    llama_sampler_chain_add(m_sampler, llama_sampler_init_penalties(
        llama_vocab_n_tokens(m_vocab), 64, 1.1f, 0.0f, 0.0f));
    llama_sampler_chain_add(m_sampler, llama_sampler_init_dist(LLAMA_DEFAULT_SEED));

    char desc[256];
    llama_model_desc(m_model, desc, sizeof(desc));
    std::cout << "[LLM] Model loaded successfully: " << desc << std::endl;
    std::cout << "[LLM] Context size: " << llama_n_ctx(m_ctx) 
              << " | Threads: " << m_nThreads << std::endl;

    return true;
}

void LlmEngine::shutdown() {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (m_sampler) {
        llama_sampler_free(m_sampler);
        m_sampler = nullptr;
    }
    if (m_ctx) {
        llama_free(m_ctx);
        m_ctx = nullptr;
    }
    if (m_model) {
        llama_model_free(m_model);
        m_model = nullptr;
    }

    m_vocab = nullptr;
    m_history.clear();

    llama_backend_free();
    std::cout << "[LLM] Engine shut down." << std::endl;
}

// ─── Chat ────────────────────────────────────────────────────────────────────

std::string LlmEngine::formatPrompt(const std::string& systemPrompt,
                                     const std::string& userMessage) const {
    // Build ChatML-format prompt that matches qwen2.5-coder's template:
    //   <|im_start|>system\n{system}<|im_end|>\n
    //   <|im_start|>user\n{user}<|im_end|>\n
    //   <|im_start|>assistant\n
    
    // First try using the model's built-in chat template
    std::vector<llama_chat_message> messages;
    
    llama_chat_message sysMsg;
    sysMsg.role = "system";
    sysMsg.content = systemPrompt.c_str();
    messages.push_back(sysMsg);
    
    // Add rolling history (last 4 messages = 2 turns, conserves context window)
    int startIdx = std::max(0, (int)m_history.size() - 4);
    for (int i = startIdx; i < (int)m_history.size(); ++i) {
        llama_chat_message msg;
        msg.role = m_history[i].role.c_str();
        msg.content = m_history[i].content.c_str();
        messages.push_back(msg);
    }
    
    llama_chat_message userMsg;
    userMsg.role = "user";
    userMsg.content = userMessage.c_str();
    messages.push_back(userMsg);
    
    // Try to use the model's built-in template
    const char* tmpl = llama_model_chat_template(m_model, nullptr);
    
    // First call to get required buffer size
    int32_t needed = llama_chat_apply_template(
        tmpl, messages.data(), messages.size(), true, nullptr, 0);
    
    if (needed > 0) {
        std::string result(needed + 1, '\0');
        llama_chat_apply_template(
            tmpl, messages.data(), messages.size(), true, 
            result.data(), (int32_t)result.size());
        result.resize(needed);
        return result;
    }
    
    // Fallback: manually construct ChatML format
    std::ostringstream oss;
    oss << "<|im_start|>system\n" << systemPrompt << "<|im_end|>\n";
    for (int i = startIdx; i < (int)m_history.size(); ++i) {
        oss << "<|im_start|>" << m_history[i].role << "\n" 
            << m_history[i].content << "<|im_end|>\n";
    }
    oss << "<|im_start|>user\n" << userMessage << "<|im_end|>\n";
    oss << "<|im_start|>assistant\n";
    return oss.str();
}

std::string LlmEngine::generate(const std::string& prompt) {
    // ── Tokenize the prompt ──────────────────────────────────────────────
    // First call: get required token count
    int32_t n_tokens = llama_tokenize(m_vocab, prompt.c_str(), (int32_t)prompt.size(),
                                       nullptr, 0, true, true);
    
    // n_tokens is negative = -(required count)
    std::vector<llama_token> tokens(std::abs(n_tokens));
    int32_t actual = llama_tokenize(m_vocab, prompt.c_str(), (int32_t)prompt.size(),
                                     tokens.data(), (int32_t)tokens.size(), true, true);
    if (actual < 0) {
        std::cerr << "[LLM] Tokenization failed." << std::endl;
        return "";
    }
    tokens.resize(actual);

    // Check if prompt fits in context
    uint32_t n_ctx = llama_n_ctx(m_ctx);
    if ((uint32_t)actual > n_ctx - 4) {
        std::cerr << "[LLM] Prompt too long for context window (" 
                  << actual << " > " << n_ctx << ")" << std::endl;
        return "";
    }

    // ── Clear KV cache for fresh inference ────────────────────────────────
    llama_memory_clear(llama_get_memory(m_ctx), false);

    // ── Process prompt in batches ────────────────────────────────────────
    llama_batch batch = llama_batch_get_one(tokens.data(), (int32_t)tokens.size());
    
    if (llama_decode(m_ctx, batch) != 0) {
        std::cerr << "[LLM] Failed to decode prompt." << std::endl;
        return "";
    }

    // ── Generate tokens ──────────────────────────────────────────────────
    std::string result;
    const int MAX_TOKENS = 256;  // Keep replies short for voice assistant

    llama_token new_token_id;
    
    for (int i = 0; i < MAX_TOKENS; ++i) {
        new_token_id = llama_sampler_sample(m_sampler, m_ctx, -1);

        // Check for end of generation
        if (llama_vocab_is_eog(m_vocab, new_token_id)) {
            break;
        }

        // Convert token to text
        char buf[256];
        int32_t n = llama_token_to_piece(m_vocab, new_token_id, buf, sizeof(buf), 0, false);
        if (n > 0) {
            result.append(buf, n);
        }

        // Prepare next batch (single token)
        llama_batch next = llama_batch_get_one(&new_token_id, 1);
        if (llama_decode(m_ctx, next) != 0) {
            std::cerr << "[LLM] Decode failed at token " << i << std::endl;
            break;
        }
    }

    // Reset sampler state for next call
    llama_sampler_reset(m_sampler);

    return result;
}

std::string LlmEngine::chat(const std::string& userMessage, const std::string& systemPrompt) {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (!m_model || !m_ctx) {
        std::cerr << "[LLM] Engine not initialized." << std::endl;
        return "";
    }

    std::string prompt = formatPrompt(systemPrompt, userMessage);
    std::string response = generate(prompt);

    // Store in rolling history
    m_history.push_back({"user", userMessage});
    m_history.push_back({"assistant", response});

    // Keep history bounded (last 4 messages = 2 turns)
    while (m_history.size() > 4) {
        m_history.erase(m_history.begin());
    }

    return response;
}
