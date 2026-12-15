// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "PhoneRemote.h"
#include "External/qrcodegen/qrcodegen.hpp"

namespace mav
{

/** Janela MENU > Controle pelo celular: liga/desliga, QR code e endereço. */
class PhoneRemotePanel : public juce::Component, private juce::Timer
{
public:
    PhoneRemotePanel (PhoneRemote& r, juce::PropertiesFile& p) : remote (r), props (p)
    {
        for (auto* b : { &onBtn, &tokenBtn, &nextUrlBtn })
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

        auto qrArea = r.removeFromTop (300).withSizeKeepingCentre (300, 300);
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
        g.setFont (uiFont (16.0f, true));
        g.setColour (Colours::accent);
        if (url.isNotEmpty())
            g.drawFittedText (url, r.removeFromTop (26), juce::Justification::centred, 1);
        else
            r.removeFromTop (26);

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
                          + "2. Aponte a câmera para o QR code e abra o endereço (não precisa instalar nada)."_t + nl
                          + "3. Se o Windows perguntar sobre o Firewall, clique em Permitir (rede privada)."_t + nl
                          + "O LOCK do computador também vale no aparelho (só o SOLO continua liberado)."_t,
                          r, juce::Justification::topLeft, 8);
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
    }

private:
    void timerCallback() override
    {
        // a rede pode mudar (Wi-Fi conectou) e o aparelho pode conectar/desconectar
        const auto now = remote.isRunning() ? remote.getUrls() : juce::StringArray();
        if (now != urls) refresh(); else repaint();
    }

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
    Btn onBtn { "DESLIGADO" }, tokenBtn { "TROCAR CÓDIGO"_t }, nextUrlBtn { "OUTRA REDE" };
    juce::StringArray urls;
    juce::String url;
    int urlIndex = 0;
    juce::Image qr;
};

} // namespace mav
