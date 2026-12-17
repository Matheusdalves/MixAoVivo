// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "PhoneRemote.h"
#include "External/qrcodegen/qrcodegen.hpp"

namespace mav
{

/** Janela MENU > Controle pelo celular: liga/desliga, QR code e endereço (em letras grandes, para digitar
    num notebook sem câmera, clique abre no navegador, e botão COPIAR ao lado). */
class PhoneRemotePanel : public juce::Component, private juce::Timer
{
public:
    PhoneRemotePanel (PhoneRemote& r, juce::PropertiesFile& p) : remote (r), props (p)
    {
        for (auto* b : { &onBtn, &tokenBtn, &nextUrlBtn, &copyBtn })
        {
            b->fontSize = 15.0f;
            addAndMakeVisible (b);
        }
        onBtn.onColour = Colours::on;
        onBtn.onText = juce::Colours::black;
        onBtn.onClick = [this]
        {
            if (remote.isRunning()) remote.stop(); else remote.start();
            props.setValue ("remoteOn", remote.isRunning());
            refresh();
        };
        tokenBtn.setTooltip ("Cria um endereço novo. Quem tinha o QR code antigo perde o acesso."_t);
        tokenBtn.onClick = [this]
        {
            remote.newToken();
            props.setValue ("remoteToken", remote.getToken());
            refresh();
        };
        nextUrlBtn.setTooltip ("O computador tem mais de uma rede (Wi-Fi e cabo, por exemplo): mostra o próximo endereço."_t);
        nextUrlBtn.onClick = [this] { ++urlIndex; refresh(); };
        copyBtn.onColour = Colours::on;
        copyBtn.onText = juce::Colours::black;
        copyBtn.setTooltip ("Copia o endereço. Cole no navegador do outro computador, ou mande para ele por mensagem."_t);
        copyBtn.onClick = [this]
        {
            if (url.isEmpty()) return;
            juce::SystemClipboard::copyTextToClipboard (url);
            copyBtn.setButtonText ("COPIADO!");
            copyBtn.setOn (true);
            copiedTicks = 3;
        };
        refresh();
        startTimer (1000);
    }

    void refresh()
    {
        const bool on = remote.isRunning();
        onBtn.setOn (on);
        onBtn.setButtonText (on ? "LIGADO" : "DESLIGADO");
        urls = on ? remote.getUrls() : juce::StringArray();
        if (urlIndex >= urls.size()) urlIndex = 0;
        nextUrlBtn.setVisible (urls.size() > 1);
        tokenBtn.setEnabled (on);
        url = urls.isEmpty() ? juce::String() : urls[urlIndex];
        copyBtn.setVisible (url.isNotEmpty());
        makeQr();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Colours::panel);
        auto r = getLocalBounds().reduced (20);
        g.setColour (Colours::text);
        g.setFont (uiFont (20.0f, true));
        g.drawText ("CONTROLE PELO CELULAR / TABLET", r.removeFromTop (30), juce::Justification::centredLeft);
        r.removeFromTop (60);   // botões

        auto qrArea = r.removeFromTop (260).withSizeKeepingCentre (260, 260);
        if (! remote.isRunning())
        {
            g.setColour (Colours::textDim);
            g.setFont (uiFont (15.0f));
            g.drawFittedText ("Ligue para mostrar o QR code."_t + juce::String::charToString (10)
                              + juce::String::charToString (10)
                              + "Não pesa no áudio: o computador só manda os números (volume, mute, cena) para o aparelho."_t,
                              qrArea.reduced (10), juce::Justification::centred, 6);
        }
        else if (! qr.isNull())
        {
            g.setColour (juce::Colours::white);
            g.fillRoundedRectangle (qrArea.toFloat(), 6.0f);
            g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
            g.drawImage (qr, qrArea.reduced (14).toFloat(), juce::RectanglePlacement::centred);
        }
        else if (remote.isRunning())
        {
            g.setColour (Colours::warn);
            g.setFont (uiFont (15.0f));
            g.drawFittedText ("O computador não está em nenhuma rede. Conecte no Wi-Fi ou no cabo de rede."_t,
                              qrArea.reduced (10), juce::Justification::centred, 4);
        }

        r.removeFromTop (12);
        {   // endereço em letras grandes: clique abre no navegador; ao lado, o botão COPIAR
            auto box = r.removeFromTop (54);
            if (url.isNotEmpty())
            {
                const auto ub = urlBounds();
                g.setColour (juce::Colours::black);
                g.fillRoundedRectangle (ub.toFloat(), 6.0f);
                g.setColour (Colours::accent);
                g.setFont (uiFont (22.0f, true));
                g.drawFittedText (url.fromFirstOccurrenceOf ("http://", false, false), ub.reduced (10, 4),
                                  juce::Justification::centred, 1, 0.55f);
                g.drawHorizontalLine (ub.getBottom() - 9, (float) ub.getX() + 14.0f, (float) ub.getRight() - 14.0f);   // sublinhado: é um link
            }
            juce::ignoreUnused (box);
        }
        r.removeFromTop (8);
        g.setFont (uiFont (12.5f));
        g.setColour (Colours::textDim);
        if (url.isNotEmpty())
            g.drawFittedText ("Clique no endereço para abrir aqui no navegador. No notebook, digite este endereço no navegador."_t,
                              r.removeFromTop (18), juce::Justification::centred, 1);
        else
            r.removeFromTop (18);

        r.removeFromTop (6);
        g.setFont (uiFont (14.0f));
        juce::String status;
        if (remote.getError().isNotEmpty()) { g.setColour (Colours::mute); status = remote.getError(); }
        else if (remote.isRunning())
        {
            const bool conn = remote.clientsActive() > 0;
            g.setColour (conn ? Colours::on : Colours::textDim);
            status = conn ? "Aparelho conectado"_t : "Esperando um aparelho..."_t;
        }
        g.drawFittedText (status, r.removeFromTop (22), juce::Justification::centred, 1);

        r.removeFromTop (10);
        g.setColour (Colours::textDim);
        g.setFont (uiFont (13.5f));
        const auto nl = juce::String::charToString (10);
        g.drawFittedText ("1. O celular, iPad ou notebook precisa estar na mesma rede Wi-Fi do computador."_t + nl
                          + "2. Celular ou iPad: aponte a câmera para o QR code (não precisa instalar nada)."_t + nl
                          + "3. Notebook ou outro computador: digite o endereço acima no navegador, ou use COPIAR e mande para ele."_t + nl
                          + "4. O celular abre só os volumes. iPad e computador abrem a tela completa (dá para trocar no aparelho)."_t + nl
                          + "5. Se o Windows perguntar sobre o Firewall, clique em Permitir (rede privada)."_t + nl
                          + "O LOCK do computador também vale no aparelho (só o SOLO continua liberado)."_t,
                          r, juce::Justification::topLeft, 12);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (20);
        r.removeFromTop (40);
        auto row = r.removeFromTop (44);
        onBtn.setBounds (row.removeFromLeft (160));
        row.removeFromLeft (8);
        tokenBtn.setBounds (row.removeFromLeft (150));
        row.removeFromLeft (8);
        nextUrlBtn.setBounds (row.removeFromLeft (150));
        copyBtn.setBounds (urlRow().removeFromRight (130));
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        setMouseCursor (url.isNotEmpty() && urlBounds().contains (e.getPosition()) ? juce::MouseCursor::PointingHandCursor
                                                                                   : juce::MouseCursor::NormalCursor);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (url.isNotEmpty() && urlBounds().contains (e.getPosition()) && ! e.mouseWasDraggedSinceMouseDown())
            juce::URL (url).launchInDefaultBrowser();
    }

private:
    void timerCallback() override
    {
        // a rede pode mudar (Wi-Fi conectou) e o aparelho pode conectar/desconectar
        if (copiedTicks > 0 && --copiedTicks == 0) { copyBtn.setButtonText ("COPIAR"); copyBtn.setOn (false); }
        const auto now = remote.isRunning() ? remote.getUrls() : juce::StringArray();
        if (now != urls) refresh(); else repaint();
    }

    // linha do endereço (mesmas medidas do paint: 20 + título 30 + botões 60 + QR 260 + 12)
    juce::Rectangle<int> urlRow() const  { return getLocalBounds().reduced (20).withTop (20 + 30 + 60 + 260 + 12).withHeight (54); }
    juce::Rectangle<int> urlBounds() const { auto r = urlRow(); r.removeFromRight (138); return r; }

    void makeQr()
    {
        qr = {};
        if (url.isEmpty()) return;
        try
        {
            const auto code = qrcodegen::QrCode::encodeText (url.toRawUTF8(), qrcodegen::QrCode::Ecc::MEDIUM);
            const int n = code.getSize(), border = 2, scale = 8;
            qr = juce::Image (juce::Image::RGB, (n + border * 2) * scale, (n + border * 2) * scale, true);
            juce::Graphics g (qr);
            g.fillAll (juce::Colours::white);
            g.setColour (juce::Colours::black);
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x)
                    if (code.getModule (x, y))
                        g.fillRect ((x + border) * scale, (y + border) * scale, scale, scale);
        }
        catch (...) { qr = {}; }
    }

    PhoneRemote& remote;
    juce::PropertiesFile& props;
    Btn onBtn { "DESLIGADO" }, tokenBtn { "TROCAR CÓDIGO"_t }, nextUrlBtn { "OUTRA REDE" }, copyBtn { "COPIAR" };
    int copiedTicks = 0;
    juce::StringArray urls;
    juce::String url;
    int urlIndex = 0;
    juce::Image qr;
};

} // namespace mav
