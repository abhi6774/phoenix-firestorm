/**
 * @file fsaiautosuggest.cpp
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

#include "llviewerprecompiledheaders.h"

#include "fsaiautosuggest.h"

#include "fsaiassistant.h"
#include "llbutton.h"
#include "lllayoutstack.h"
#include "lltexteditor.h"
#include "llviewercontrol.h"

namespace
{
    constexpr F32 POLL_PERIOD = 0.25f;
    constexpr S32 CLOSE_BTN_WIDTH = 20;
    constexpr S32 BTN_GAP = 3;
}

FSAIAutoSuggest::FSAIAutoSuggest(LLTextEditor* input, LLLayoutPanel* bar, conv_key_fn_t conv_key_fn,
                                 const std::string& auto_reply_setting)
    : LLEventTimer(POLL_PERIOD)
    , mBar(bar)
    , mConvKeyFn(std::move(conv_key_fn))
    , mReplySetting(auto_reply_setting)
    , mAlive(std::make_shared<bool>(true))
{
    if (input)
    {
        mInput = input->getHandle();
    }

    if (mBar)
    {
        for (S32 i = 0; i < MAX_SUGGESTIONS; ++i)
        {
            mButtons[i] = mBar->getChild<LLButton>(llformat("ai_autosuggest_%d", i));
            mButtons[i]->setClickedCallback([this, i](LLUICtrl*, const LLSD&) { onPick(i); });
        }
        mCloseBtn = mBar->getChild<LLButton>("ai_autosuggest_close");
        mCloseBtn->setClickedCallback([this](LLUICtrl*, const LLSD&)
        {
            mDismissedFor = currentText();
            if (mDismissedFor.empty())
            {
                mReplySuggestions.clear(); // dismissed the replies to the latest message
            }
            hide();
        });
        mBar->setVisible(false);
    }
}

FSAIAutoSuggest::~FSAIAutoSuggest()
{
    *mAlive = false;
}

bool FSAIAutoSuggest::isEnabled() const
{
    static LLCachedControl<bool> enabled(gSavedSettings, "FSAISuggestionsEnabled");
    return mBar && enabled && FSAIAssistant::isConfigured();
}

bool FSAIAutoSuggest::isAutoRewrite() const
{
    static LLCachedControl<bool> automatic(gSavedSettings, "FSAIAutoSuggest");
    return automatic;
}

std::string FSAIAutoSuggest::currentText() const
{
    LLTextEditor* input = dynamic_cast<LLTextEditor*>(mInput.get());
    if (!input)
    {
        return {};
    }
    std::string text = input->getText();
    LLStringUtil::trim(text);
    return text;
}

void FSAIAutoSuggest::onKeystroke()
{
    mDirty = true;
    const F64 now = LLTimer::getElapsedSeconds();
    mLastKeystroke = now;

    // Empty input: rewrites no longer make sense, but replies to the latest message do.
    if (currentText().empty())
    {
        mLastRequested.clear();
        mDismissedFor.clear();
        if (!mReplySuggestions.empty() && isEnabled())
        {
            show(mReplySuggestions);
        }
        else
        {
            hide();
        }
    }
}

void FSAIAutoSuggest::onTextSent()
{
    ++mRequestId; // drop any reply still in flight
    mDirty = false;
    mReplyPending = false;
    mReplySuggestions.clear();
    mLastRequested.clear();
    mDismissedFor.clear();
    hide();
}

void FSAIAutoSuggest::onIncomingMessage()
{
    if (!isEnabled() || mReplySetting.empty() || !gSavedSettings.getBOOL(mReplySetting))
    {
        return;
    }

    // Short delay so a burst of lines from the other person becomes one request.
    mReplyPending = true;
    mReplyDue = LLTimer::getElapsedSeconds() + 0.8;
    mReplySuggestions.clear();
}

void FSAIAutoSuggest::hide()
{
    mSuggestions.clear();
    if (mBar && mBar->getVisible())
    {
        mBar->setVisible(false);
    }
}

bool FSAIAutoSuggest::tick()
{
    if (!isEnabled())
    {
        hide();
        mReplyPending = false;
        return false;
    }

    LLUICtrl* input = mInput.get();
    const F64 now = LLTimer::getElapsedSeconds();

    // Replies to a new incoming message. Only generated while the chat is actually on screen,
    // so messages in hidden tabs or minimized windows don't cost API calls until opened.
    if (mReplyPending && now >= mReplyDue && input && input->isInVisibleChain())
    {
        mReplyPending = false;
        if (currentText().empty())
        {
            requestReplies();
        }
        // If the user is already typing, the pause-triggered rewrite takes over.
    }

    // Keep the strip laid out if the floater was resized while suggestions are shown.
    if (mBar->getVisible() && !mSuggestions.empty())
    {
        layoutButtons(llmin((S32)mSuggestions.size(), MAX_SUGGESTIONS));
    }

    if (!mDirty || !isAutoRewrite())
    {
        return false;
    }

    static LLCachedControl<F32> delay(gSavedSettings, "FSAIAutoSuggestDelay");
    if (now - mLastKeystroke < (F64)llmax((F32)delay, 0.3f))
    {
        return false;
    }
    mDirty = false;

    const std::string text = currentText();
    static LLCachedControl<S32> min_chars(gSavedSettings, "FSAIAutoSuggestMinChars");
    if (text.empty()
        || (S32)utf8str_to_wstring(text).size() < min_chars
        || text[0] == '/'                 // chat commands and gestures
        || text == mLastRequested
        || text == mDismissedFor)
    {
        return false;
    }

    request(text);
    return false;
}

void FSAIAutoSuggest::request(const std::string& text)
{
    mLastRequested = text;
    const U32 request_id = ++mRequestId;
    const std::string conv_key = mConvKeyFn ? mConvKeyFn() : std::string();
    std::weak_ptr<bool> alive = mAlive;

    FSAIAssistant::instance().requestSuggestions(text, gSavedSettings.getString("FSAISuggestionStyle"), conv_key,
        [this, alive, request_id, text](const std::vector<std::string>& suggestions)
        {
            auto guard = alive.lock();
            if (!guard || !*guard || request_id != mRequestId)
            {
                return; // floater gone or a newer request superseded this one
            }
            if (currentText() != text)
            {
                return; // user kept typing; a new request will follow after the next pause
            }
            show(suggestions);
        },
        [](const std::string& error)
        {
            // Stay quiet while typing; the manual AI button shows errors.
            LL_DEBUGS("AIAssistant") << "Auto suggestion failed: " << error << LL_ENDL;
        });
}

void FSAIAutoSuggest::requestReplies()
{
    const U32 request_id = ++mRequestId;
    const std::string conv_key = mConvKeyFn ? mConvKeyFn() : std::string();
    std::weak_ptr<bool> alive = mAlive;

    FSAIAssistant::instance().requestReplies(conv_key,
        [this, alive, request_id](const std::vector<std::string>& suggestions)
        {
            auto guard = alive.lock();
            if (!guard || !*guard || request_id != mRequestId)
            {
                return;
            }
            mReplySuggestions = suggestions;
            // Only pop them up if the user hasn't started typing in the meantime;
            // otherwise they come back when the input is cleared.
            if (currentText().empty())
            {
                show(suggestions);
            }
        },
        [](const std::string& error)
        {
            LL_DEBUGS("AIAssistant") << "Reply suggestions failed: " << error << LL_ENDL;
        });
}

void FSAIAutoSuggest::show(const std::vector<std::string>& suggestions)
{
    if (!mBar)
    {
        return;
    }

    mSuggestions = suggestions;
    const S32 count = llmin((S32)mSuggestions.size(), MAX_SUGGESTIONS);
    if (count == 0)
    {
        hide();
        return;
    }

    for (S32 i = 0; i < MAX_SUGGESTIONS; ++i)
    {
        const bool used = i < count;
        mButtons[i]->setVisible(used);
        if (used)
        {
            mButtons[i]->setLabel(mSuggestions[i]);
            mButtons[i]->setToolTip(mSuggestions[i]);
        }
    }

    mBar->setVisible(true);
    layoutButtons(count);
}

// Split the strip width evenly between the visible suggestions, like a phone keyboard bar.
void FSAIAutoSuggest::layoutButtons(S32 count)
{
    const LLRect bar_rect = mBar->getLocalRect();
    const S32 left_pad = 4;
    const S32 avail = bar_rect.getWidth() - left_pad - CLOSE_BTN_WIDTH - BTN_GAP * (count + 1);
    const S32 width = llmax(avail / llmax(count, 1), 30);

    S32 x = left_pad;
    for (S32 i = 0; i < count; ++i)
    {
        LLRect r = mButtons[i]->getRect();
        r.setLeftTopAndSize(x, r.mTop, width, r.getHeight());
        mButtons[i]->setRect(r);
        x += width + BTN_GAP;
    }

    LLRect close_rect = mCloseBtn->getRect();
    close_rect.setLeftTopAndSize(bar_rect.getWidth() - CLOSE_BTN_WIDTH - 2, close_rect.mTop, CLOSE_BTN_WIDTH, close_rect.getHeight());
    mCloseBtn->setRect(close_rect);
}

void FSAIAutoSuggest::onPick(S32 index)
{
    LLTextEditor* input = dynamic_cast<LLTextEditor*>(mInput.get());
    if (!input || index < 0 || index >= (S32)mSuggestions.size())
    {
        return;
    }

    const std::string picked = mSuggestions[index];
    input->setText(picked);
    input->endOfDoc();
    input->setFocus(true);

    // Don't immediately re-suggest for the text the user just accepted.
    mLastRequested = picked;
    mDirty = false;
    hide();
}
