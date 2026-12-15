// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Common/License.h"
#include "UI/Theme.h"

namespace mav
{

/** Tela de ativação: aparece na abertura quando este computador ainda não foi liberado. */
class ActivationComponent : public juce::Component
{
public:
    ActivationComponent (juce::PropertiesFile& s, std::function<void()> activated, std::function<void()> quit)
        : settings (s), onActivated (std::move (activated)), onQuit (std::move (quit))
    {
        code = License::machineCode();
        const bool blocked = settings.getBoolValue ("licencaBloqueada");

        title.setText ("ATIVAR O MIX AO VIVO", juce::dontSendNotification);
        title.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        title.setColour (juce::Label::textColourId, Colours::text);

        const auto expired = settings.getValue ("licenca").isNotEmpty();
        body.setText (blocked ? "Este computador foi bloqueado. Fale com o Matheus para liberar de novo."_t
                              : (expired ? "O plano deste computador venceu. Renove em VER PLANOS e cole aqui a chave nova."_t
                                         : "Este computador ainda não está liberado. Escolha um plano em VER PLANOS, "_t
                                           + "informe o código abaixo na página da compra e cole aqui a chave que aparecer."),
                      juce::dontSendNotification);
        body.setFont (juce::FontOptions (15.0f));
        body.setColour (juce::Label::textColourId, Colours::textDim);
        body.setJustificationType (juce::Justification::topLeft);

        codeLabel.setText ("Código deste computador:"_t, juce::dontSendNotification);
        codeLabel.setColour (juce::Label::textColourId, Colours::textDim);

        codeValue.setText (code, juce::dontSendNotification);
        codeValue.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 26.0f, juce::Font::bold));
        codeValue.setColour (juce::Label::textColourId, Colours::accent);
        codeValue.setJustificationType (juce::Justification::centred);

        copyButton.setButtonText ("COPIAR CÓDIGO"_t);
        copyButton.onClick = [this]
        {
            juce::SystemClipboard::copyTextToClipboard (code);
            copyButton.setButtonText ("COPIADO"_t);
        };

        keyLabel.setText ("Chave:", juce::dontSendNotification);
        keyLabel.setColour (juce::Label::textColourId, Colours::textDim);
        keyEditor.setMultiLine (true, true);
        keyEditor.setReturnKeyStartsNewLine (false);
        keyEditor.setTextToShowWhenEmpty ("Cole aqui a chave (começa com MAV)"_t, Colours::textDim);
        keyEditor.onReturnKey = [this] { tryActivate(); };

        activateButton.setButtonText ("ATIVAR");
        activateButton.setColour (juce::TextButton::buttonColourId, Colours::accent);
        activateButton.onClick = [this] { tryActivate(); };

        plansButton.setButtonText ("VER PLANOS");
        plansButton.onClick = [] { juce::URL (License::siteUrl).launchInDefaultBrowser(); };

        trialButton.setButtonText ("TESTAR 7 DIAS GRÁTIS"_t);
        trialButton.setEnabled (! blocked && ! expired);
        trialButton.onClick = [this] { startTrial(); };

        quitButton.setButtonText ("SAIR");
        quitButton.onClick = [this] { if (onQuit) onQuit(); };

        ownerButton.setButtonText ("Sou o dono: carregar o arquivo dono.chave");
        ownerButton.setColour (juce::TextButton::buttonColourId, Colours::background);
        ownerButton.setColour (juce::TextButton::textColourOffId, Colours::textDim);
        ownerButton.onClick = [this] { loadOwnerFile(); };

        message.setColour (juce::Label::textColourId, Colours::mute);
        message.setJustificationType (juce::Justification::centredLeft);

        for (auto* c : std::initializer_list<juce::Component*> { &title, &body, &codeLabel, &codeValue, &copyButton, &keyLabel,
                                                                &keyEditor, &activateButton, &plansButton, &trialButton, &quitButton, &ownerButton, &message })
            addAndMakeVisible (c);

        setSize (680, 470);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Colours::background);
        g.setColour (Colours::panel);
        g.fillRoundedRectangle (codeValue.getBounds().expanded (8, 4).toFloat(), 6.0f);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (28, 22);
        title.setBounds (r.removeFromTop (34));
        body.setBounds (r.removeFromTop (56));
        codeLabel.setBounds (r.removeFromTop (24));
        r.removeFromTop (6);
        auto codeRow = r.removeFromTop (48);
        copyButton.setBounds (codeRow.removeFromRight (150).reduced (0, 6));
        codeRow.removeFromRight (16);
        codeValue.setBounds (codeRow.reduced (8, 4));
        r.removeFromTop (18);
        keyLabel.setBounds (r.removeFromTop (24));
        keyEditor.setBounds (r.removeFromTop (90));
        r.removeFromTop (8);
        message.setBounds (r.removeFromTop (26));
        r.removeFromTop (8);
        auto buttons = r.removeFromTop (38);
        activateButton.setBounds (buttons.removeFromRight (140));
        buttons.removeFromRight (10);
        quitButton.setBounds (buttons.removeFromRight (100));
        plansButton.setBounds (buttons.removeFromLeft (120));
        buttons.removeFromLeft (10);
        trialButton.setBounds (buttons.removeFromLeft (190));
        ownerButton.setBounds (r.removeFromBottom (26).removeFromLeft (320));
    }

private:
    void tryActivate()
    {
        const auto err = License::activate (settings, keyEditor.getText());
        if (err.isNotEmpty()) { message.setText (err, juce::dontSendNotification); return; }
        if (onActivated) onActivated();
    }

    void startTrial()
    {
        trialButton.setEnabled (false);
        message.setText ("Liberando o teste grátis..."_t, juce::dontSendNotification);
        juce::Component::SafePointer<ActivationComponent> safe (this);
        juce::Thread::launch ([safe]
        {
            const auto result = License::fetchTrialKey();
            juce::MessageManager::callAsync ([safe, result]
            {
                if (safe == nullptr) return;
                if (result.startsWith ("!"))
                {
                    safe->message.setText (result.substring (1), juce::dontSendNotification);
                    safe->trialButton.setEnabled (true);
                    return;
                }
                safe->keyEditor.setText (result);
                safe->tryActivate();
            });
        });
    }

    void loadOwnerFile()
    {
        chooser = std::make_unique<juce::FileChooser> ("Escolha o arquivo dono.chave",
                                                       juce::File::getSpecialLocation (juce::File::userHomeDirectory), "*.chave");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this] (const juce::FileChooser& fc)
            {
                const auto f = fc.getResult();
                if (f == juce::File()) return;
                const auto err = License::installOwnerFile (settings, f);
                if (err.isNotEmpty()) { message.setText (err, juce::dontSendNotification); return; }
                juce::Logger::writeToLog ("Licença: chave de dono instalada"_t);
                if (onActivated) onActivated();
            });
    }

    juce::PropertiesFile& settings;
    std::function<void()> onActivated, onQuit;
    juce::String code;
    juce::Label title, body, codeLabel, codeValue, keyLabel, message;
    juce::TextButton copyButton, activateButton, plansButton, trialButton, quitButton, ownerButton;
    juce::TextEditor keyEditor;
    std::unique_ptr<juce::FileChooser> chooser;
};

class ActivationWindow : public juce::DocumentWindow
{
public:
    ActivationWindow (juce::PropertiesFile& settings, std::function<void()> activated, std::function<void()> quit)
        : DocumentWindow ("Mix Ao Vivo", Colours::background, DocumentWindow::closeButton), onQuit (quit)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new ActivationComponent (settings, std::move (activated), std::move (quit)), true);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }

    void closeButtonPressed() override { if (onQuit) onQuit(); }

private:
    std::function<void()> onQuit;
};

/** Só no computador do dono: gera a chave de um computador (MENU > Liberar um computador). */
inline void showKeyGenerator (juce::PropertiesFile& settings)
{
    const auto priv = License::ownerKey (settings);
    if (priv.isEmpty()) return;

    auto* w = new juce::AlertWindow ("LIBERAR UM COMPUTADOR",
                                     "Cole o código que a pessoa mandou e escreva o nome dela."_t,
                                     juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("code", {}, "Código do computador:"_t);
    w->addTextEditor ("name", {}, "Nome de quem vai usar:"_t);
    w->addButton ("GERAR CHAVE", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancelar", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([w, priv, &settings] (int r)
    {
        const auto code = License::normaliseCode (w->getTextEditorContents ("code"));
        const auto name = w->getTextEditorContents ("name").trim();
        if (r != 1) return;
        if (code.isEmpty())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "LIBERAR UM COMPUTADOR",
                "Esse código não está certo. Ele tem 16 letras e números, ex.: K7QD-2MXA-9FJT-B4WE."_t);
            return;
        }
        const auto key = License::makeKey (priv, code, name);
        License::recordIssued (settings, code, name);
        juce::SystemClipboard::copyTextToClipboard (key);
        juce::Logger::writeToLog ("Licença: chave gerada para "_t + code + " (" + name + ")");

        auto* done = new juce::AlertWindow ("CHAVE GERADA",
            "A chave já foi copiada. Mande para "_t + (name.isEmpty() ? juce::String ("a pessoa") : name)
            + " colar na tela de ativação. A lista de quem você liberou fica em "_t
            + License::folder (settings).getChildFile (License::issuedFileName).getFullPathName(),
            juce::MessageBoxIconType::NoIcon);
        done->addTextEditor ("key", key, "Chave:");
        done->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        done->enterModalState (true, nullptr, true);
    }), true);
}

} // namespace mav
