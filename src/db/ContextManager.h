#pragma once

#include <string>
#include <map>
#include <vector>

struct sqlite3;

namespace moonlight {
namespace db {

struct ConversationEntry {
    std::string role;
    std::string content;
    std::string timestamp;
};

struct ReminderEntry {
    int id;
    int target_time;
    std::string message;
};

class ContextManager {
public:
    ContextManager(const std::string& dbPath);
    ~ContextManager();

    bool initialize();

    // Key-value memory store
    std::string getMemory(const std::string& key);
    bool setMemory(const std::string& key, const std::string& value);

    // Fetches all user preferences to inject into the LLM context
    std::string getAllContextAsString();

    // Conversation history (#9)
    bool addConversation(const std::string& role, const std::string& content);
    std::vector<ConversationEntry> getRecentConversations(int limit = 10);
    std::string getRecentConversationsAsString(int limit = 6);

    // Reminders
    bool addReminder(int target_time_sec, const std::string& message);
    std::vector<ReminderEntry> getDueReminders(int current_time_sec);
    bool deleteReminder(int id);

private:
    std::string dbPath_;
    sqlite3* db_;
};

} // namespace db
} // namespace moonlight
