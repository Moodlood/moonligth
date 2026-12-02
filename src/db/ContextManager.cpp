#include "ContextManager.h"
#include <iostream>
#include <sqlite3.h>
#include <algorithm>

namespace moonlight {
namespace db {

ContextManager::ContextManager(const std::string& dbPath) : dbPath_(dbPath), db_(nullptr) {}

ContextManager::~ContextManager() {
    if (db_) {
        sqlite3_close(db_);
    }
}

bool ContextManager::initialize() {
    if (sqlite3_open(dbPath_.c_str(), &db_) != SQLITE_OK) {
        std::cerr << "[DB] Failed to open database: " << sqlite3_errmsg(db_) << std::endl;
        return false;
    }

    // Create key-value memory table
    const char* createMemorySQL = R"(
        CREATE TABLE IF NOT EXISTS memory (
            key TEXT PRIMARY KEY,
            value TEXT NOT NULL
        );
    )";

    // Create conversation history table
    const char* createConversationSQL = R"(
        CREATE TABLE IF NOT EXISTS conversation_log (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            role TEXT NOT NULL,
            content TEXT NOT NULL,
            created_at DATETIME DEFAULT CURRENT_TIMESTAMP
        );
    )";

    // Create reminders table
    const char* createRemindersSQL = R"(
        CREATE TABLE IF NOT EXISTS reminders (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            target_time INTEGER NOT NULL,
            message TEXT NOT NULL
        );
    )";

    char* errMsg = nullptr;
    if (sqlite3_exec(db_, createMemorySQL, nullptr, nullptr, &errMsg) != SQLITE_OK) {
        std::cerr << "[DB] Failed to create memory table: " << errMsg << std::endl;
        sqlite3_free(errMsg);
        return false;
    }

    if (sqlite3_exec(db_, createConversationSQL, nullptr, nullptr, &errMsg) != SQLITE_OK) {
        std::cerr << "[DB] Failed to create conversation table: " << errMsg << std::endl;
        sqlite3_free(errMsg);
        return false;
    }

    if (sqlite3_exec(db_, createRemindersSQL, nullptr, nullptr, &errMsg) != SQLITE_OK) {
        std::cerr << "[DB] Failed to create reminders table: " << errMsg << std::endl;
        sqlite3_free(errMsg);
        return false;
    }

    std::cout << "[DB] Initialized ContextManager successfully." << std::endl;
    return true;
}

std::string ContextManager::getMemory(const std::string& key) {
    if (!db_) return "";

    std::string value = "";
    sqlite3_stmt* stmt = nullptr;
    const char* sql = "SELECT value FROM memory WHERE key = ?;";

    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, key.c_str(), -1, SQLITE_STATIC);
        
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            const unsigned char* text = sqlite3_column_text(stmt, 0);
            if (text) {
                value = std::string(reinterpret_cast<const char*>(text));
            }
        }
        sqlite3_finalize(stmt);
    }
    return value;
}

bool ContextManager::setMemory(const std::string& key, const std::string& value) {
    if (!db_) return false;

    sqlite3_stmt* stmt = nullptr;
    const char* sql = "INSERT OR REPLACE INTO memory (key, value) VALUES (?, ?);";

    bool success = false;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, key.c_str(), -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, value.c_str(), -1, SQLITE_STATIC);
        
        if (sqlite3_step(stmt) == SQLITE_DONE) {
            success = true;
        } else {
            std::cerr << "[DB] Failed to insert/replace memory: " << sqlite3_errmsg(db_) << std::endl;
        }
        sqlite3_finalize(stmt);
    }
    return success;
}

std::string ContextManager::getAllContextAsString() {
    if (!db_) return "";

    std::string contextStr = "User Preferences/Memory:\n";
    sqlite3_stmt* stmt = nullptr;
    const char* sql = "SELECT key, value FROM memory;";

    int count = 0;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const unsigned char* keyStr = sqlite3_column_text(stmt, 0);
            const unsigned char* valStr = sqlite3_column_text(stmt, 1);
            if (keyStr && valStr) {
                contextStr += "- " + std::string(reinterpret_cast<const char*>(keyStr)) + ": " + std::string(reinterpret_cast<const char*>(valStr)) + "\n";
                count++;
            }
        }
        sqlite3_finalize(stmt);
    }
    
    if (count == 0) return "";
    return contextStr;
}

// ─── Conversation History (#9) ───────────────────────────────────────────────

bool ContextManager::addConversation(const std::string& role, const std::string& content) {
    if (!db_) return false;

    sqlite3_stmt* stmt = nullptr;
    const char* sql = "INSERT INTO conversation_log (role, content) VALUES (?, ?);";

    bool success = false;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, role.c_str(), -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, content.c_str(), -1, SQLITE_STATIC);
        
        if (sqlite3_step(stmt) == SQLITE_DONE) {
            success = true;
        }
        sqlite3_finalize(stmt);
    }

    // Keep only last 100 conversations to prevent unbounded growth
    sqlite3_exec(db_, "DELETE FROM conversation_log WHERE id NOT IN (SELECT id FROM conversation_log ORDER BY id DESC LIMIT 100);", nullptr, nullptr, nullptr);

    return success;
}

std::vector<ConversationEntry> ContextManager::getRecentConversations(int limit) {
    std::vector<ConversationEntry> results;
    if (!db_) return results;

    sqlite3_stmt* stmt = nullptr;
    const char* sql = "SELECT role, content, created_at FROM conversation_log ORDER BY id DESC LIMIT ?;";

    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, limit);
        
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            ConversationEntry entry;
            const unsigned char* role = sqlite3_column_text(stmt, 0);
            const unsigned char* content = sqlite3_column_text(stmt, 1);
            const unsigned char* ts = sqlite3_column_text(stmt, 2);
            if (role) entry.role = reinterpret_cast<const char*>(role);
            if (content) entry.content = reinterpret_cast<const char*>(content);
            if (ts) entry.timestamp = reinterpret_cast<const char*>(ts);
            results.push_back(entry);
        }
        sqlite3_finalize(stmt);
    }

    // Reverse so oldest is first
    std::reverse(results.begin(), results.end());
    return results;
}

std::string ContextManager::getRecentConversationsAsString(int limit) {
    auto convos = getRecentConversations(limit);
    if (convos.empty()) return "";

    std::string result = "Recent Conversation History:\n";
    for (const auto& entry : convos) {
        result += "- " + entry.role + ": " + entry.content + "\n";
    }
    return result;
}

// ─── Reminders ───────────────────────────────────────────────────────────────

bool ContextManager::addReminder(int target_time_sec, const std::string& message) {
    if (!db_) return false;
    sqlite3_stmt* stmt = nullptr;
    const char* sql = "INSERT INTO reminders (target_time, message) VALUES (?, ?);";
    bool success = false;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, target_time_sec);
        sqlite3_bind_text(stmt, 2, message.c_str(), -1, SQLITE_STATIC);
        if (sqlite3_step(stmt) == SQLITE_DONE) success = true;
        sqlite3_finalize(stmt);
    }
    return success;
}

std::vector<ReminderEntry> ContextManager::getDueReminders(int current_time_sec) {
    std::vector<ReminderEntry> results;
    if (!db_) return results;
    sqlite3_stmt* stmt = nullptr;
    const char* sql = "SELECT id, target_time, message FROM reminders WHERE target_time <= ?;";
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, current_time_sec);
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            ReminderEntry entry;
            entry.id = sqlite3_column_int(stmt, 0);
            entry.target_time = sqlite3_column_int(stmt, 1);
            const unsigned char* msg = sqlite3_column_text(stmt, 2);
            if (msg) entry.message = reinterpret_cast<const char*>(msg);
            results.push_back(entry);
        }
        sqlite3_finalize(stmt);
    }
    return results;
}

bool ContextManager::deleteReminder(int id) {
    if (!db_) return false;
    sqlite3_stmt* stmt = nullptr;
    const char* sql = "DELETE FROM reminders WHERE id = ?;";
    bool success = false;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, id);
        if (sqlite3_step(stmt) == SQLITE_DONE) success = true;
        sqlite3_finalize(stmt);
    }
    return success;
}

} // namespace db
} // namespace moonlight
