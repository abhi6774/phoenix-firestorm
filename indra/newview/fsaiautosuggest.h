/**
 * @file fsaiautosuggest.h
 * @brief Keyboard-style AI rewrite suggestions shown above a chat input while typing.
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

#ifndef FS_AIAUTOSUGGEST_H
#define FS_AIAUTOSUGGEST_H

#include "lleventtimer.h"
#include "llhandle.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

class LLButton;
class LLLayoutPanel;
class LLTextEditor;
class LLUICtrl;

/**
 * Owned by a chat floater. Watches the input editor; after the user pauses typing
 * (FSAIAutoSuggestDelay) it asks FSAIAssistant for rewrites with conversation context
 * and shows them in the "ai_autosuggest_holder" strip right above the input field.
 * Clicking a suggestion replaces the typed text.
 */
class FSAIAutoSuggest : public LLEventTimer
{
public:
    typedef std::function<std::string()> conv_key_fn_t;

    // auto_reply_setting: name of the Boolean setting that enables reply suggestions for this window
    // (FSAIAutoReplyIM or FSAIAutoReplyNearby).
    FSAIAutoSuggest(LLTextEditor* input, LLLayoutPanel* bar, conv_key_fn_t conv_key_fn,
                    const std::string& auto_reply_setting);
    ~FSAIAutoSuggest() override;

    void onKeystroke();   // call from the floater's keystroke handler
    void onTextSent();    // call after the message was sent
    void onIncomingMessage(); // call when someone else posted in this conversation
    void hide();

    bool tick() override; // polls the typing pause

private:
    static constexpr S32 MAX_SUGGESTIONS = 3;

    bool isEnabled() const;       // master switch + provider configured
    bool isAutoRewrite() const;   // rewrite-while-typing switch
    std::string currentText() const;
    void request(const std::string& text);
    void requestReplies();
    void show(const std::vector<std::string>& suggestions);
    void layoutButtons(S32 count);
    void onPick(S32 index);

    LLHandle<LLUICtrl>          mInput;
    LLLayoutPanel*              mBar{ nullptr };
    LLButton*                   mButtons[MAX_SUGGESTIONS]{};
    LLButton*                   mCloseBtn{ nullptr };
    std::vector<std::string>    mSuggestions;
    std::vector<std::string>    mReplySuggestions; // replies to the latest message, restored when input is cleared

    conv_key_fn_t               mConvKeyFn;
    std::string                 mLastRequested;   // text we last asked about (or picked)
    std::string                 mDismissedFor;    // text the user dismissed suggestions for
    F64                         mLastKeystroke{ 0.0 };
    bool                        mDirty{ false };
    std::string                 mReplySetting;
    bool                        mReplyPending{ false };
    F64                         mReplyDue{ 0.0 };
    U32                         mRequestId{ 0 };
    std::shared_ptr<bool>       mAlive;           // guards async callbacks after destruction
};

#endif // FS_AIAUTOSUGGEST_H
