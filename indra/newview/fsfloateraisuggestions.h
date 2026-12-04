/**
 * @file fsfloateraisuggestions.h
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

#ifndef FS_FLOATERAISUGGESTIONS_H
#define FS_FLOATERAISUGGESTIONS_H

#include "llfloater.h"

class LLButton;
class LLComboBox;
class LLTextBox;
class LLTextEditor;

class FSFloaterAISuggestions : public LLFloater
{
public:
    static constexpr S32 MAX_SUGGESTIONS = 3;

    FSFloaterAISuggestions(const LLSD& key);
    bool postBuild() override;

    // Open the floater for the given chat input and request suggestions for its text.
    // conv_key identifies the conversation for context (see FSAIAssistant::recordMessage).
    static void showFor(LLTextEditor* input, const std::string& conv_key = LLStringUtil::null);

private:
    void setTarget(LLTextEditor* input, const std::string& conv_key);
    void requestSuggestions();
    void onSuggestions(U32 request_id, const std::vector<std::string>& suggestions);
    void onError(U32 request_id, const std::string& error);
    void onUse(S32 index);
    void setBusy(bool busy);

    LLHandle<LLUICtrl>  mTarget;
    std::string         mOriginalText;
    std::string         mConvKey;
    U32                 mRequestId{ 0 };

    LLComboBox*         mStyleCombo{ nullptr };
    LLTextBox*          mStatusText{ nullptr };
    LLButton*           mRegenerateBtn{ nullptr };
    LLTextEditor*       mSuggestionText[MAX_SUGGESTIONS]{};
    LLButton*           mUseBtn[MAX_SUGGESTIONS]{};
};

#endif // FS_FLOATERAISUGGESTIONS_H
