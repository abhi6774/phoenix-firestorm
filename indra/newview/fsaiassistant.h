/**
 * @file fsaiassistant.h
 * @brief AI writing assistant: rewrite suggestions and chat translation
 *        through OpenAI, Google Gemini, Anthropic Claude or Moonshot Kimi.
 *
 * $LicenseInfo:firstyear=2026&license=fsviewerlgpl$
 * Phoenix Firestorm Viewer Source Code
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 * $/LicenseInfo$
 */

#ifndef FS_AIASSISTANT_H
#define FS_AIASSISTANT_H

#include "llsingleton.h"

#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

/**
 * Settings used (all in settings.xml):
 *   FSAISuggestionsEnabled  - show the AI suggestion button in chat bars
 *   FSAIProvider            - "openai" | "google" | "claude" | "kimi"
 *   FSAI<Provider>APIKey    - API key per provider
 *   FSAI<Provider>Model     - model id per provider
 *   FSAIKimiEndpoint        - Moonshot base URL (international or China)
 *   FSAISuggestionStyle     - default rewrite style
 *   FSAIAutoSuggest         - show suggestions automatically while typing
 *   FSAIAutoSuggestDelay    - seconds of typing pause before asking
 *   FSAIAutoSuggestMinChars - minimum message length for auto suggestions
 *   FSAIUseConversationContext - send who you talk to + recent lines + summary
 *   FSAIContextMessages     - number of recent lines sent verbatim
 *   FSAIRememberConversations - keep a rolling per-avatar summary on disk
 *   FSAIAutoReplyIM / FSAIAutoReplyNearby - suggest replies when a message arrives
 *
 * Translation of incoming chat uses the existing translation pipeline:
 * set TranslationService to "ai" and LLTranslate routes requests here.
 */
class FSAIAssistant : public LLSingleton<FSAIAssistant>
{
    LLSINGLETON_EMPTY_CTOR(FSAIAssistant);
    LOG_CLASS(FSAIAssistant);

public:
    typedef std::function<void(bool ok, const std::string& text_or_error, S32 status)> completion_cb_t;
    typedef std::function<void(const std::vector<std::string>& suggestions)> suggestions_cb_t;
    typedef std::function<void(const std::string& error)> error_cb_t;
    typedef std::function<void(const std::string& translation, const std::string& detected_lang)> translate_success_cb_t;
    typedef std::function<void(S32 status, const std::string& error)> translate_failure_cb_t;

    static std::string getProvider();
    static std::string getAPIKey(const std::string& provider);
    static std::string getModel(const std::string& provider);
    static bool isConfigured();
    static bool suggestionsEnabled();

    // Generic one-shot completion against the configured provider.
    void complete(const std::string& system_prompt, const std::string& user_text, completion_cb_t cb);

    // Ask for up to 3 rewrites of the given text in the given style.
    // conv_key identifies the conversation (see recordMessage) for context; may be empty.
    void requestSuggestions(const std::string& text, const std::string& style, const std::string& conv_key,
                            suggestions_cb_t success, error_cb_t failure);

    // Suggest 3 replies to the latest message(s) of the conversation.
    void requestReplies(const std::string& conv_key, suggestions_cb_t success, error_cb_t failure);

    // ---- Conversation context / memory ----
    // conv_key: "nearby", "im_<avatar uuid>" or "group_<session uuid>".
    void recordMessage(const std::string& conv_key, const std::string& speaker, const std::string& text, bool is_self);
    // Human readable description, e.g. "a private IM with Jane Doe (jane.doe)".
    void setConversationInfo(const std::string& conv_key, const std::string& description);
    // Context block sent with suggestion requests. May start a background summary update.
    std::string buildContext(const std::string& conv_key);

    // Translate text into to_lang (ISO 639-1). Signature matches LLTranslate's callbacks.
    void translate(const std::string& text, const std::string& to_lang,
                   translate_success_cb_t success, translate_failure_cb_t failure);

    // Send a tiny request to verify key/model of the given provider settings.
    void testConnection(const std::string& provider, const std::string& key, const std::string& model,
                        completion_cb_t cb);

private:
    struct ChatLine
    {
        std::string speaker;
        std::string text;
        bool self{ false };
    };

    struct Conversation
    {
        std::deque<ChatLine> lines;
        std::string description;
        std::string summary;
        bool summary_loaded{ false };
        bool summarizing{ false };
    };

    Conversation& getConversation(const std::string& conv_key);
    void maybeSummarize(const std::string& conv_key, Conversation& conv);
    static bool isPersistent(const std::string& conv_key);
    static std::string memoryFile(const std::string& conv_key);
    static std::string formatLines(const std::deque<ChatLine>& lines, size_t first, size_t last);

    std::map<std::string, Conversation> mConversations;

    void completionCoro(std::string provider, std::string key, std::string model,
                        std::string system_prompt, std::string user_text, completion_cb_t cb);
};

#endif // FS_AIASSISTANT_H
