// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once

#include "UI/Host.h"

namespace mav
{

/** Controle pelo celular, tablet ou outro notebook (mesma rede Wi-Fi).

    O app abre uma página web pequena na rede local (porta 8090). O aparelho abre o endereço (QR code),
    desenha a tela de toque e pergunta o estado algumas vezes por segundo. O PC só manda números (JSON).
    Duas telas: "/" (celular: só os volumes, cenas e BANDA AUTO) e "/completo" (iPad e navegador de computador:
    OVERVIEW com os plugins, RACK, SHOW e BANDA AUTO). A página "/" passa sozinha para a completa em tela grande.

    Peso no áudio: nenhum. Nada roda no callback de áudio:
     - o servidor é uma thread própria que fica parada esperando conexão;
     - o estado é montado na thread de mensagens, 10 vezes por segundo e só enquanto algum aparelho está conectado;
     - os comandos do aparelho viram chamadas na thread de mensagens (as mesmas dos botões da tela). */
class PhoneRemote : private juce::Thread,
                    private juce::Timer
{
public:
    explicit PhoneRemote (UIHost&);
    ~PhoneRemote() override;

    bool start();                  // abre a porta (devolve false se não conseguiu)
    void stop();
    bool isRunning() const         { return listener != nullptr; }
    int getPort() const            { return port; }
    juce::StringArray getUrls() const;   // um endereço por placa de rede (Wi-Fi, cabo)
    int clientsActive() const;     // aparelhos que perguntaram nos últimos 3 s
    juce::String getError() const  { return error; }
    void newToken();               // troca o código: quem tinha o endereço antigo perde o acesso
    juce::String getToken() const  { const juce::ScopedLock sl (lock); return token; }
    void setToken (const juce::String& t);

    std::function<void()> onStateChanged;   // para a janela do QR atualizar

    /** Thread de mensagens: aplica um comando do aparelho (a=out/in/mute/on/solo/soloclear/recall/next/prev/block/band/learn,
        e da tela completa: plugopen/plugclose/pmouse (espelho do plugin)/bypass/automix/ammode/duck/afb/store/storenew/undo/tap/bpm/param). */
    void command (const juce::StringPairArray& q);
    void refreshStateNow();                  // monta o estado já (autoteste)
    juce::String buildParams (int rack, int slot) const;   // thread de mensagens: parâmetros de um plugin (JSON)

private:
    void run() override;
    void timerCallback() override;
    void handle (juce::StreamingSocket&);
    juce::String buildState (bool full) const;       // thread de mensagens (full = tela completa: plugins, entradas etc.)
    bool fullActive() const;

    UIHost& host;
    std::unique_ptr<juce::StreamingSocket> listener;
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("MixAoVivo remoto").withNumberOfThreads (4) };
    int port = 8090;
    juce::String error;

    juce::CriticalSection lock;    // nunca usado pelo áudio
    juce::String token;
    juce::String stateJson { "{}" }, stateFullJson { "{}" };
    std::atomic<juce::uint32> lastRequestMs { 0 }, lastFullRequestMs { 0 };
    bool pendingRefresh = false;   // thread de mensagens
    int wasActive = 0;

    juce::WeakReference<PhoneRemote>::Master masterReference;
    friend class juce::WeakReference<PhoneRemote>;
    juce::WeakReference<PhoneRemote> self;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PhoneRemote)
};

} // namespace mav
