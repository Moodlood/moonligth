#ifndef VOICE_ASSISTANT_H
#define VOICE_ASSISTANT_H

#include <string>

namespace moonlight {
namespace db {
class ContextManager;
}
namespace ocr { class OcrEngine; }
namespace network { class MoodlinkBridge; }
}

// Initialize audio, whisper, and the native LLM engine
bool initVoiceAssistant(const std::string& whisperModelPath, 
                        const std::string& llmModelPath,
                        int whisperThreads,
                        int llmThreads,
                        bool useGpu = false);

void setContextManager(moonlight::db::ContextManager* db);
void setOcrEngine(moonlight::ocr::OcrEngine* ocr);
void setMoodlinkBridge(moonlight::network::MoodlinkBridge* bridge);

// Toggle recording state
void setVoiceRecording(bool record);

// Teardown — safely joins worker thread before freeing resources
void cleanupVoiceAssistant();

// Continuous Conversation state
bool isSentenceFinished();
bool isAssistantBusy();
void resetSilenceData();

// TTS — exposed for use by plugins and other modules
void speakText(const std::string& text);
void speakProactive(const std::string& text);

#endif
