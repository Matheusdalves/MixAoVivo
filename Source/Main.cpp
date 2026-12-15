// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#include "Common/Updater.h"
#include "UI/MainComponent.h"
#include "UI/ActivationWindow.h"
#include "Engine/Vst3QuickList.h"
#include "Show/SuperRackImport.h"
#if JUCE_WINDOWS
extern "C" __declspec(dllimport) unsigned int __stdcall SetErrorMode (unsigned int);
extern "C" __declspec(dllimport) void* __stdcall SetUnhandledExceptionFilter (void*);
extern "C" __declspec(dllimport) void* __stdcall GetCurrentProcess();
extern "C" __declspec(dllimport) int __stdcall TerminateProcess (void*, unsigned int);
static long __stdcall mavDescribeCrash (void*) { TerminateProcess (GetCurrentProcess(), 3); return 1; }
#endif
#include "UI/Theme.h"

namespace mav
{

// experimento: aplica um preset XML da Waves direto no estado do plugin
static void applyWavesPresetFile (juce::AudioPluginInstance& inst, const juce::File& f, juce::XmlElement& root)
{
    juce::MemoryBlock mb;
    const bool okConv = SuperRackImport::convertPreset (f.loadFileAsString(), inst.getPluginDescription(), mb);
    if (okConv) inst.setStateInformation (mb.getData(), (int) mb.getSize());
    root.setAttribute ("applied", okConv ? (int) mb.getSize() : -1);
}

class MainWindow : public juce::DocumentWindow
{
public:
    MainWindow (const juce::String& name, juce::Component* content)
        : DocumentWindow (name, Colours::background, DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (content, true);
        setResizable (true, true);
        setResizeLimits (960, 540, 10000, 10000);
        // Cabe na tela: em notebook (ex.: 1366x768) o tamanho salvo pode ser maior que a tela,
        // e a janela abria com a barra de título para fora. Desconta a barra de título nativa.
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const auto area = d->userArea.reduced (8);
            const int titleBar = 40;
            const int w = juce::jmin (getWidth(), area.getWidth());
            const int h = juce::jmin (getHeight(), area.getHeight() - titleBar);
            setResizeLimits (juce::jmin (960, w), juce::jmin (540, h), 10000, 10000);
            setSize (w, h);
            setTopLeftPosition (area.getX() + (area.getWidth() - w) / 2,
                                area.getY() + titleBar + (area.getHeight() - titleBar - h) / 2);
        }
        else
            centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }

    void closeButtonPressed() override
    {
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }
};

/** Tradução dos textos internos do JUCE (seletor de áudio, lista de plugins). */
static juce::String portugueseStrings()
{
    return R"MAV(language: Portuguese (Brazil)
countries: br pt

"Audio device type:" = "Tipo de driver:"
"Output:" = "Saída:"
"Input:" = "Entrada:"
"Device:" = "Dispositivo:"
"Test" = "Testar"
"Testing" = "Testando"
"Plays a test tone" = "Toca um tom de teste"
"Active output channels:" = "Saídas ativas:"
"Active input channels:" = "Entradas ativas:"
"Sample rate:" = "Taxa de amostragem:"
"Audio buffer size:" = "Tamanho do buffer:"
"Control Panel" = "Painel do driver"
"Opens the device's own control panel" = "Abre o painel de controle da própria interface"
"Reset Device" = "Reiniciar interface"
"Resets the audio interface - sometimes needed after changing a device's properties in its custom control panel" = "Reinicia a interface - às vezes necessário depois de mudar algo no painel do driver"
"Show advanced settings..." = "Mostrar configurações avançadas..."
"none" = "nenhum"
"(no audio input channels found)" = "(nenhuma entrada encontrada)"
"(no audio output channels found)" = "(nenhuma saída encontrada)"
"Error when trying to open audio device!" = "Erro ao abrir a interface de áudio!"
"Options..." = "Opções..."
"Clear list" = "Limpar lista"
"Remove selected plug-in from list" = "Remover plugin selecionado da lista"
"Remove plug-in from list" = "Remover plugin da lista"
"Show folder containing selected plug-in" = "Abrir pasta do plugin selecionado"
"Show folder containing plug-in" = "Abrir pasta do plugin"
"Remove any plug-ins whose files no longer exist" = "Remover plugins cujos arquivos não existem mais"
"Scan for new or updated XFMTX plug-ins" = "Escanear plugins XFMTX novos ou atualizados"
"Remove all XFMTX plug-ins" = "Remover todos os plugins XFMTX"
"Select folders to scan..." = "Escolher pastas para escanear..."
"Scanning for plug-ins..." = "Escaneando plugins..."
"Searching for all possible plug-in files..." = "Procurando arquivos de plugin..."
"Plugin Scanning" = "Escaneamento de plugins"
"Scan complete" = "Escaneamento concluído"
"Scan" = "Escanear"
"Cancel" = "Cancelar"
"Name" = "Nome"
"Format" = "Formato"
"Category" = "Categoria"
"Manufacturer" = "Fabricante"
"Description" = "Descrição"
"Deactivated after failing to initialise correctly" = "Desativado: falhou ao inicializar"
"The following files appeared to be plugin files, but failed to load correctly" = "Estes arquivos parecem plugins, mas não carregaram corretamente"
"The following files encountered fatal errors during validation" = "Estes arquivos deram erro grave na verificação"
)MAV"_t;
}

class MixAoVivoApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    // --describe roda em paralelo com o app aberto (leitura de plugin num processo separado)
    bool moreThanOneInstanceAllowed() override          { return getCommandLineParameters().contains ("--describe=") || getCommandLineParameters().contains ("--checkupdate="); }

    void initialise (const juce::String& commandLine) override
    {
        // Teste da busca de atualização: --checkupdate=<arquivo.txt> grava o resultado e sai
        if (commandLine.contains ("--checkupdate="))
        {
            const auto out = juce::File (commandLine.fromFirstOccurrenceOf ("--checkupdate=", false, false).unquoted().trim());
            const auto i = mav::Updater::check();
            out.replaceWithText ("atual=" + mav::Updater::currentVersion() + " ok=" + juce::String ((int) i.ok)
                                 + " versao=" + i.version + " nova=" + juce::String ((int) i.isNewer())
                                 + " arquivo=" + i.assetName + " erro=" + i.error);
            quit();
            return;
        }
        // Modo "leitor de plugin": abre só o arquivo do plugin, grava a descrição e sai.
        // Se o plugin derrubar este processo, o app principal continua de pé.
        if (commandLine.contains ("--describe="))
        {
           #if JUCE_WINDOWS
            // se o plugin travar, sai na hora (sem a janela/relatório de erro do Windows)
            SetErrorMode (0x0001u | 0x0002u | 0x8000u);
            SetUnhandledExceptionFilter ((void*) &mavDescribeCrash);
           #endif
            juce::String file, out, only, dumpWaves;
            bool dump = false;
            for (auto& a : getCommandLineParameterArray())
            {
                if (a.startsWith ("--describe=")) file = a.fromFirstOccurrenceOf ("=", false, false).unquoted();
                if (a.startsWith ("--out="))      out = a.fromFirstOccurrenceOf ("=", false, false).unquoted();
                if (a.startsWith ("--only="))     only = a.fromFirstOccurrenceOf ("=", false, false).unquoted();
                if (a == "--dumpstate")           dump = true;
                if (a.startsWith ("--applywaves=")) dumpWaves = a.fromFirstOccurrenceOf ("=", false, false).unquoted();
            }
            juce::AudioPluginFormatManager fm;
            fm.addDefaultFormats();
            juce::OwnedArray<juce::PluginDescription> found;
            if (only.isNotEmpty() && file.endsWithIgnoreCase (".vst3"))
            {
                // só os plugins pedidos (rápido, para arquivos com centenas de plugins)
                mav::Vst3QuickList::list (juce::File (file), only == "*" ? juce::StringArray() : juce::StringArray::fromTokens (only, "|", {}), found);
            }
            else
                for (auto* f : fm.getFormats())
                    if (f->fileMightContainThisPluginType (file))
                        f->findAllTypesForFile (found, file);
            juce::XmlElement root ("FOUND");
            root.setAttribute ("file", file);
            root.setAttribute ("exists", juce::File (file).exists() ? 1 : 0);
            root.setAttribute ("formats", fm.getNumFormats());
            for (auto* d : found) root.addChildElement (d->createXml().release());
            if (dump && ! found.isEmpty())
            {
                // teste/diagnóstico: abre o primeiro e grava o estado e os parâmetros
                juce::String err;
                if (auto inst = fm.createPluginInstance (*found[0], 48000.0, 512, err))
                {
                    if (dumpWaves.isNotEmpty())
                        mav::applyWavesPresetFile (*inst, juce::File (dumpWaves), root);
                    juce::MemoryBlock mb;
                    inst->getStateInformation (mb);
                    auto* st = root.createNewChildElement ("STATE");
                    st->setAttribute ("size", (int) mb.getSize());
                    st->addTextElement (mb.toBase64Encoding());
                    for (auto* p : inst->getParameters())
                    {
                        auto* pe = root.createNewChildElement ("PARAM");
                        pe->setAttribute ("name", p->getName (64));
                        pe->setAttribute ("value", p->getValue());
                        pe->setAttribute ("text", p->getCurrentValueAsText());
                    }
                }
                else root.setAttribute ("instanceError", err);
            }
            if (out.isNotEmpty()) root.writeTo (juce::File (out));
            // sai direto: alguns plugins (ex.: WaveShell) travam ao descarregar
           #if JUCE_WINDOWS
            TerminateProcess (GetCurrentProcess(), found.isEmpty() ? 2u : 0u);
           #endif
            std::_Exit (found.isEmpty() ? 2 : 0);
        }

        // Prioridade alta para o processo: menos chance de o sistema atrasar o áudio
        juce::Process::setPriority (juce::Process::HighPriority);

        juce::PropertiesFile::Options opts;
        opts.applicationName = "MixAoVivo";
        opts.filenameSuffix = "settings";
        opts.folderName = "MixAoVivo";
        opts.osxLibrarySubFolder = "Application Support";
        opts.millisecondsBeforeSaving = 2000;
        properties.setStorageParameters (opts);

        juce::LookAndFeel::setDefaultLookAndFeel (&theme);
        juce::LocalisedStrings::setCurrentMappings (new juce::LocalisedStrings (portugueseStrings(), false));

        logger.reset (juce::FileLogger::createDefaultAppLogger ("MixAoVivo", "MixAoVivo.log",
                                                                getApplicationName() + " " + getApplicationVersion()));
        juce::Logger::setCurrentLogger (logger.get());

        // Liberação por computador: sem chave válida, mostra a tela de ativação antes de abrir o app
        auto& settings = *properties.getUserSettings();
        juce::String licensedTo;
        // Plano mensal/anual com a chave vencida: tenta renovar pelo site antes de pedir a ativação
        if (! License::isLicensed (settings) && License::hasTimedKey (settings) && ! settings.getBoolValue ("licencaBloqueada"))
        {
            juce::Logger::writeToLog ("Licença: chave do plano venceu, tentando renovar pelo site"_t);
            License::applyRenewedKey (settings, License::fetchRenewedKey (8000));
        }
        if (! License::isLicensed (settings, &licensedTo))
        {
            juce::Logger::writeToLog ("Licença: computador não liberado (código "_t + License::machineCode() + ")");
            activationWindow = std::make_unique<ActivationWindow> (settings,
                [this, commandLine]
                {
                    juce::MessageManager::callAsync ([this, commandLine]
                    {
                        activationWindow.reset();
                        startApp (commandLine);
                    });
                },
                [this] { quit(); });
            return;
        }
        juce::Logger::writeToLog ("Licença: liberado para "_t + licensedTo);
        startApp (commandLine);
    }

    void startApp (const juce::String& commandLine)
    {
        // Confere em segundo plano se este computador foi bloqueado (vale na próxima abertura, nunca no meio do show)
        juce::Thread::launch ([]
        {
            const int blocked = License::checkBlocked();
            juce::MessageManager::callAsync ([blocked]
            {
                if (auto* app = dynamic_cast<MixAoVivoApplication*> (juce::JUCEApplication::getInstance()))
                    License::applyBlocked (*app->properties.getUserSettings(), blocked);
            });
        });

        // Plano mensal/anual: renova a chave em segundo plano (vale a partir da próxima abertura se mudar algo)
        if (License::hasTimedKey (*properties.getUserSettings()))
            juce::Thread::launch ([]
            {
                const auto key = License::fetchRenewedKey();
                if (key.isEmpty()) return;
                juce::MessageManager::callAsync ([key]
                {
                    if (auto* app = dynamic_cast<MixAoVivoApplication*> (juce::JUCEApplication::getInstance()))
                        License::applyRenewedKey (*app->properties.getUserSettings(), key);
                });
            });

        engine = std::make_unique<RackEngine>();
        auto savedDevice = properties.getUserSettings()->getXmlValue ("audioDevice");
        engine->initialiseDevice (savedDevice.get());

        profiles.loadAll();
        show = std::make_unique<Show> (*engine);

        mainComponent = new MainComponent (*engine, *show, properties, profiles);
        mainWindow = std::make_unique<MainWindow> (getApplicationName(), mainComponent);
        if (! commandLine.contains ("--autotest"))
            mainComponent->loadStartupShow();

        if (commandLine.contains ("--autotest"))
            juce::MessageManager::callAsync ([this] { if (mainComponent != nullptr) mainComponent->runSelfTest(); });
    }

    void shutdown() override
    {
        if (mainComponent != nullptr)
            mainComponent->saveSettings();

        mainWindow.reset();      // fecha as janelas dos plugins antes de destruí-los
        mainComponent = nullptr;
        show.reset();
        engine.reset();
        activationWindow.reset();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        juce::Logger::setCurrentLogger (nullptr);
        logger.reset();
    }

    void systemRequestedQuit() override
    {
        if (mainComponent == nullptr) { quit(); return; }   // ainda na tela de ativação
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Sair",
            "Fechar o Mix Ao Vivo? O show fica salvo automaticamente."_t, "Sair", "Cancelar", nullptr,
            juce::ModalCallbackFunction::create ([this] (int result) { if (result == 1) quit(); }));
    }

    void anotherInstanceStarted (const juce::String&) override {}

private:
    Theme theme;
    std::unique_ptr<juce::FileLogger> logger;
    juce::ApplicationProperties properties;
    std::unique_ptr<RackEngine> engine;
    ProfileLibrary profiles;
    std::unique_ptr<Show> show;
    MainComponent* mainComponent = nullptr; // pertence à mainWindow
    std::unique_ptr<MainWindow> mainWindow;
    std::unique_ptr<ActivationWindow> activationWindow;
};

} // namespace mav

START_JUCE_APPLICATION (mav::MixAoVivoApplication)
