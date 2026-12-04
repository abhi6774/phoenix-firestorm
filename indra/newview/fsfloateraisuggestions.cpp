/**
 * @file fsfloateraisuggestions.cpp
 * @brief Shows AI rewrite suggestions for the text in a chat input bar.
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

#include "fsfloateraisuggestions.h"

#include "fsaiassistant.h"
#include "llbutton.h"
#include "llcombobox.h"
#include "llfloaterreg.h"
#include "llnotificationsutil.h"
#include "lltextbox.h"
#include "lltexteditor.h"
#include "llviewercontrol.h"

FSFloaterAISuggestions::FSFloaterAISuggestions(const LLSD& key)
    : LLFloater(key)
{
}

bool FSFloaterAISuggestions::postBuild()
{
    mStyleCombo = getChild<LLComboBox>("style_combo");
    mStatusText = getChild<LLTextBox>("status_text");
    mRegenerateBtn = getChild<LLButton>("regenerate_btn");

    for (S32 i = 0; i < MAX_SUGGESTIONS; ++i)
    {
        mSuggestionText[i] = getChild<LLTextEditor>(llformat("suggestion_%d", i));
        mUseBtn[i] = getChild<LLButton>(llformat("use_btn_%d", i));
        mUseBtn[i]->setClickedCallback([this, i](LLUICtrl*, const LLSD&) { onUse(i); });
    }

    mStyleCombo->setValue(gSavedSettings.getString("FSAISuggestionStyle"));
    mStyleCombo->setCommitCallback([this](LLUICtrl*, const LLSD&)
    {
        gSavedSettings.setString("FSAISuggestionStyle", mStyleCombo->getValue().asString());
        requestSuggestions();
    });
    mRegenerateBtn->setClickedCallback([this](LLUICtrl*, const LLSD&) { requestSuggestions(); });
    getChild<LLButton>("close_btn")->setClickedCallback([this](LLUICtrl*, const LLSD&) { closeFloater(); });

    return true;
}

// static
void FSFloaterAISuggestions::showFor(LLTextEditor* input, const std::string& conv_key)
{
    if (!input)
    {
        return;
    }

    std::string text = input->getText();
    LLStringUtil::trim(text);
    if (text.empty())
    {
        LLNotificationsUtil::add("GenericAlert", LLSD().with("MESSAGE", "Type a message first, then click the AI button to get suggestions."));
        return;
    }

    if (!FSAIAssistant::isConfigured())
    {
        LLNotificationsUtil::add("GenericAlert", LLSD().with("MESSAGE",
            "The AI assistant is not configured yet. Open Preferences > Chat > AI Assistant, choose a provider and enter its API key."));
        return;
    }

    FSFloaterAISuggestions* floater = LLFloaterReg::showTypedInstance<FSFloaterAISuggestions>("fs_ai_suggestions");
    if (floater)
    {
        floater->setTarget(input, conv_key);
        floater->requestSuggestions();
    }
}

void FSFloaterAISuggestions::setTarget(LLTextEditor* input, const std::string& conv_key)
{
    mConvKey = conv_key;
    mTarget = input->getHandle();
    mOriginalText = input->getText();
    LLStringUtil::trim(mOriginalText);
}

void FSFloaterAISuggestions::setBusy(bool busy)
{
    mRegenerateBtn->setEnabled(!busy);
    mStyleCombo->setEnabled(!busy);
}

void FSFloaterAISuggestions::requestSuggestions()
{
    for (S32 i = 0; i < MAX_SUGGESTIONS; ++i)
    {
        mSuggestionText[i]->clear();
        mUseBtn[i]->setEnabled(false);
    }

    if (mOriginalText.empty())
    {
        mStatusText->setText(getString("no_text"));
        return;
    }

    const U32 request_id = ++mRequestId;
    mStatusText->setText(getString("working"));
    setBusy(true);

    LLHandle<LLFloater> handle = getHandle();
    FSAIAssistant::instance().requestSuggestions(mOriginalText, mStyleCombo->getValue().asString(), mConvKey,
        [handle, request_id](const std::vector<std::string>& suggestions)
        {
            if (auto self = static_cast<FSFloaterAISuggestions*>(handle.get()))
            {
                self->onSuggestions(request_id, suggestions);
            }
        },
        [handle, request_id](const std::string& error)
        {
            if (auto self = static_cast<FSFloaterAISuggestions*>(handle.get()))
            {
                self->onError(request_id, error);
            }
        });
}

void FSFloaterAISuggestions::onSuggestions(U32 request_id, const std::vector<std::string>& suggestions)
{
    if (request_id != mRequestId)
    {
        return; // superseded by a newer request
    }

    setBusy(false);
    mStatusText->setText(getString("ready"));
    for (S32 i = 0; i < MAX_SUGGESTIONS; ++i)
    {
        const bool has = i < (S32)suggestions.size();
        mSuggestionText[i]->setText(has ? suggestions[i] : LLStringUtil::null);
        mUseBtn[i]->setEnabled(has);
    }
}

void FSFloaterAISuggestions::onError(U32 request_id, const std::string& error)
{
    if (request_id != mRequestId)
    {
        return;
    }

    setBusy(false);
    mStatusText->setText(getString("failed") + " " + error);
}

void FSFloaterAISuggestions::onUse(S32 index)
{
    LLTextEditor* input = dynamic_cast<LLTextEditor*>(mTarget.get());
    if (!input)
    {
        mStatusText->setText(getString("target_gone"));
        return;
    }

    input->setText(mSuggestionText[index]->getText());
    input->endOfDoc();
    input->setFocus(true);
    closeFloater();
}
