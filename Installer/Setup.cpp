// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

// Instalador / desinstalador do Mix Ao Vivo para Windows.
//
// Um único .exe faz tudo:
//   MixAoVivoSetup --pack --app=<Mix Ao Vivo.exe> --out=<Setup.exe>   (usado no build: junta o app compactado no fim do instalador)
//   MixAoVivo-Setup-x.y.z.exe                                         (instala; /S = sem janelas, --dir=<pasta>, --no-desktop)
//   "Desinstalar Mix Ao Vivo.exe" --uninstall                         (remove; /S = sem janelas)
//   ... --snapshot=<pasta>                                            (grava as telas em PNG, para conferência)
//
// Instala só para o usuário atual (em %LOCALAPPDATA%\Programs\Mix Ao Vivo), sem pedir administrador.

#include <juce_gui_basics/juce_gui_basics.h>
#include "SetupData.h"
#include "UI/Theme.h"
#include "Common/Text.h"

int  mavCountProcesses (const wchar_t* exeName);
bool mavCloseProcesses (const wchar_t* exeName);
void mavDeleteFileLater (const wchar_t* path);

using namespace mav;

namespace
{
const juce::String appName    = "Mix Ao Vivo";
const juce::String appExe     = "Mix Ao Vivo.exe";
const wchar_t*     appExeW    = L"Mix Ao Vivo.exe";
const juce::String uninstExe  = "Desinstalar Mix Ao Vivo.exe";
const juce::String regKey     = "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\MixAoVivo";
const juce::String appVersion = JUCE_APPLICATION_VERSION_STRING;
constexpr char     magic[8]   = { 'M', 'A', 'V', 'S', 'E', 'T', 'U', 'P' };

juce::File selfFile() { return juce::File::getSpecialLocation (juce::File::currentExecutableFile); }

// --------------------------------------------------------------------------------------------
// Pacote: [instalador][zip com o app][tamanho do instalador: int64][tamanho do zip: int64]["MAVSETUP"]
// --------------------------------------------------------------------------------------------
struct Payload
{
    juce::MemoryBlock zip;
    juce::int64 stubSize = 0;
};

bool readPayload (Payload& p, bool loadZip)
{
    juce::FileInputStream in (selfFile());
    if (! in.openedOk()) return false;
    const auto len = in.getTotalLength();
    if (len < 24) return false;
    in.setPosition (len - 24);
    const auto stub = in.readInt64();
    const auto zipSize = in.readInt64();
    char m[8] {};
    in.read (m, 8);
    if (std::memcmp (m, magic, 8) != 0 || stub <= 0 || zipSize <= 0 || stub + zipSize + 24 != len) return false;
    p.stubSize = stub;
    if (loadZip)
    {
        in.setPosition (stub);
        p.zip.setSize ((size_t) zipSize);
        if (in.read (p.zip.getData(), (int) zipSize) != (int) zipSize) return false;
    }
    return true;
}

int pack (const juce::File& app, const juce::File& out)
{
    if (! app.existsAsFile()) { std::fprintf (stderr, "app nao encontrado\n"); return 1; }
    juce::MemoryOutputStream zipData;
    {
        juce::ZipFile::Builder b;
        b.addFile (app, 9, appExe);
        if (! b.writeToStream (zipData, nullptr)) return 2;
    }
    out.getParentDirectory().createDirectory();
    out.deleteFile();
    juce::FileInputStream self (selfFile());
    juce::FileOutputStream os (out);
    if (! self.openedOk() || ! os.openedOk()) return 3;
    const auto stubSize = self.getTotalLength();
    os.writeFromInputStream (self, stubSize);
    os.write (zipData.getData(), zipData.getDataSize());
    os.writeInt64 ((juce::int64) stubSize);
    os.writeInt64 ((juce::int64) zipData.getDataSize());
    os.write (magic, 8);
    os.flush();
    return os.getStatus().wasOk() ? 0 : 4;
}

// --------------------------------------------------------------------------------------------
// Lugares
// --------------------------------------------------------------------------------------------
juce::File defaultInstallDir()
{
    return juce::File::getSpecialLocation (juce::File::windowsLocalAppData).getChildFile ("Programs").getChildFile (appName);
}

juce::File existingInstallDir()
{
    const auto s = juce::WindowsRegistry::getValue (regKey + "\\InstallLocation");
    if (s.isNotEmpty() && juce::File::isAbsolutePath (s) && juce::File (s).getChildFile (appExe).existsAsFile())
        return juce::File (s);
    return {};
}

juce::String installedVersion() { return juce::WindowsRegistry::getValue (regKey + "\\DisplayVersion"); }

juce::File startMenuLink()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Microsoft\\Windows\\Start Menu\\Programs").getChildFile (appName + ".lnk");
}
juce::File desktopLink() { return juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile (appName + ".lnk"); }
juce::File settingsDir() { return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("MixAoVivo"); }

/** A pasta escolhida sempre termina em "Mix Ao Vivo" (assim a desinstalação nunca apaga a pasta errada). */
juce::File normaliseDir (juce::File d)
{
    if (! d.getFileName().equalsIgnoreCase (appName)) d = d.getChildFile (appName);
    return d;
}

// --------------------------------------------------------------------------------------------
// Instalar / desinstalar
// --------------------------------------------------------------------------------------------
juce::String doInstall (const juce::MemoryBlock& zip, juce::int64 stubSize, juce::File dir, bool desktop, double& progress,
                        bool waitForApp = false)
{
    dir = normaliseDir (dir);
    progress = 0.05;
    // atualização pelo próprio app: ele fecha sozinho logo depois de abrir o instalador; espera até 20 s
    for (int i = 0; waitForApp && i < 80 && mavCountProcesses (appExeW) > 0; ++i)
        juce::Thread::sleep (250);
    if (mavCountProcesses (appExeW) > 0)
    {
        mavCloseProcesses (appExeW);
        juce::Thread::sleep (600);
    }
    progress = 0.15;

    if (! dir.createDirectory())
        return "Não foi possível criar a pasta "_t + dir.getFullPathName() + ". Escolha outra pasta."_t;
    auto probe = dir.getChildFile (".mav_teste");
    if (! probe.replaceWithText ("ok"))
        return "Sem permissão para gravar em "_t + dir.getFullPathName() + ". Escolha outra pasta (por exemplo, a sugerida)."_t;
    probe.deleteFile();

    {
        juce::MemoryInputStream mis (zip, false);
        juce::ZipFile z (mis);
        if (z.getNumEntries() == 0) return "O instalador está corrompido (pacote vazio). Baixe/gere o instalador de novo."_t;
        for (int i = 0; i < z.getNumEntries(); ++i)
        {
            const auto r = z.uncompressEntry (i, dir, true);
            if (r.failed())
                return "Erro ao copiar os arquivos: "_t + r.getErrorMessage()
                       + ". Se o Mix Ao Vivo estiver aberto, feche e tente de novo."_t;
            progress = 0.15 + 0.5 * (i + 1) / z.getNumEntries();
        }
    }
    const auto exe = dir.getChildFile (appExe);
    if (! exe.existsAsFile()) return "O Mix Ao Vivo não foi copiado. Tente de novo."_t;

    // desinstalador = este mesmo programa, sem o pacote
    {
        auto un = dir.getChildFile (uninstExe);
        if (un != selfFile())
        {
            un.deleteFile();
            juce::FileInputStream in (selfFile());
            juce::FileOutputStream out (un);
            if (! in.openedOk() || ! out.openedOk()) return "Não foi possível criar o desinstalador."_t;
            out.writeFromInputStream (in, stubSize > 0 ? stubSize : -1);
        }
    }
    progress = 0.8;

    // atalhos
    startMenuLink().getParentDirectory().createDirectory();
    exe.createShortcut ("Mix Ao Vivo - rack de plugins para show ao vivo", startMenuLink());
    if (desktop) exe.createShortcut ("Mix Ao Vivo - rack de plugins para show ao vivo", desktopLink());
    progress = 0.9;

    // "Aplicativos instalados" do Windows
    juce::int64 bytes = 0;
    for (const auto& f : dir.findChildFiles (juce::File::findFiles, true)) bytes += f.getSize();
    const auto un = dir.getChildFile (uninstExe).getFullPathName();
    juce::WindowsRegistry::setValue (regKey + "\\DisplayName", appName);
    juce::WindowsRegistry::setValue (regKey + "\\DisplayVersion", appVersion);
    juce::WindowsRegistry::setValue (regKey + "\\Publisher", appName);
    juce::WindowsRegistry::setValue (regKey + "\\DisplayIcon", exe.getFullPathName() + ",0");
    juce::WindowsRegistry::setValue (regKey + "\\InstallLocation", dir.getFullPathName());
    juce::WindowsRegistry::setValue (regKey + "\\UninstallString", "\"" + un + "\" --uninstall");
    juce::WindowsRegistry::setValue (regKey + "\\QuietUninstallString", "\"" + un + "\" --uninstall /S");
    juce::WindowsRegistry::setValue (regKey + "\\InstallDate", juce::Time::getCurrentTime().formatted ("%Y%m%d"));
    juce::WindowsRegistry::setValue (regKey + "\\NoModify", (juce::uint32) 1);
    juce::WindowsRegistry::setValue (regKey + "\\NoRepair", (juce::uint32) 1);
    juce::WindowsRegistry::setValue (regKey + "\\EstimatedSize", (juce::uint32) (bytes / 1024));
    progress = 1.0;
    return {};
}

juce::String doUninstall (const juce::File& dir, bool removeSettings, double& progress)
{
    progress = 0.1;
    if (mavCountProcesses (appExeW) > 0)
    {
        mavCloseProcesses (appExeW);
        juce::Thread::sleep (600);
    }
    progress = 0.3;
    juce::String problems;
    if (dir.isDirectory())
    {
        if (! dir.getChildFile (appExe).deleteFile()) problems = "Não foi possível apagar "_t + appExe + ". ";
        dir.getChildFile (uninstExe).deleteFile();
        // só apaga a pasta inteira se ela for a pasta "Mix Ao Vivo" criada pelo instalador
        if (dir.getFileName().equalsIgnoreCase (appName))
            dir.deleteRecursively();
    }
    progress = 0.6;
    startMenuLink().deleteFile();
    desktopLink().deleteFile();
    juce::WindowsRegistry::deleteKey (regKey);
    if (removeSettings) settingsDir().deleteRecursively();
    progress = 1.0;
    return problems;
}

// --------------------------------------------------------------------------------------------
// Tela
// --------------------------------------------------------------------------------------------
class Wizard : public juce::Component
{
public:
    enum class Page { welcome, working, done, error, unConfirm, unWorking, unDone };

    Wizard (bool uninstallMode, juce::File uninstallDir)
        : uninstall (uninstallMode), unDir (uninstallDir)
    {
        logo = juce::ImageCache::getFromMemory (SetupData::icon_png, SetupData::icon_pngSize);
        hasPayload = readPayload (payloadInfo, false);
        const auto existing = existingInstallDir();
        updating = existing != juce::File();
        dirEditor.setText ((updating ? existing : defaultInstallDir()).getFullPathName(), false);
        dirEditor.setFont (uiFont (14.0f));
        dirEditor.setIndents (8, 7);

        for (auto* t : { &desktopBox, &launchBox, &settingsBox })
        {
            t->setColour (juce::ToggleButton::textColourId, Colours::text);
            t->setColour (juce::ToggleButton::tickColourId, Colours::accent);
            t->setColour (juce::ToggleButton::tickDisabledColourId, Colours::textDim);
        }
        desktopBox.setToggleState (true, juce::dontSendNotification);
        launchBox.setToggleState (true, juce::dontSendNotification);

        mainButton.setColour (juce::TextButton::buttonColourId, Colours::accent);
        mainButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
        progressBar.setColour (juce::ProgressBar::foregroundColourId, Colours::accent);
        progressBar.setColour (juce::ProgressBar::backgroundColourId, Colours::control);

        browseButton.onClick = [this] { browse(); };
        mainButton.onClick   = [this] { mainAction(); };
        cancelButton.onClick = [] { juce::JUCEApplication::getInstance()->systemRequestedQuit(); };

        for (juce::Component* c : { (juce::Component*) &dirEditor, (juce::Component*) &browseButton, (juce::Component*) &desktopBox,
                                    (juce::Component*) &launchBox, (juce::Component*) &settingsBox, (juce::Component*) &mainButton,
                                    (juce::Component*) &cancelButton, (juce::Component*) &progressBar })
            addChildComponent (c);

        showPage (uninstall ? Page::unConfirm : (hasPayload ? Page::welcome : Page::error));
        if (! uninstall && ! hasPayload)
            errorText = "Este arquivo é só a base do instalador (sem o app dentro). Use o arquivo MixAoVivo-Setup-"_t + appVersion + ".exe.";
        setSize (640, 420);
    }

    void showPage (Page p)
    {
        page = p;
        const bool welcome = p == Page::welcome, confirm = p == Page::unConfirm;
        const bool working = p == Page::working || p == Page::unWorking;
        dirEditor.setVisible (welcome);
        browseButton.setVisible (welcome);
        desktopBox.setVisible (welcome);
        launchBox.setVisible (welcome);
        settingsBox.setVisible (confirm);
        progressBar.setVisible (working);
        mainButton.setVisible (! working);
        cancelButton.setVisible (welcome || confirm);

        if (welcome)      mainButton.setButtonText (updating ? "ATUALIZAR" : "INSTALAR");
        else if (confirm) mainButton.setButtonText ("DESINSTALAR");
        else if (p == Page::done) mainButton.setButtonText ("CONCLUIR");
        else              mainButton.setButtonText ("FECHAR");
        mainButton.setColour (juce::TextButton::buttonColourId, confirm ? Colours::mute : Colours::accent);
        resized();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Colours::background);
        auto r = getLocalBounds();

        // cabeçalho
        auto head = r.removeFromTop (104);
        g.setGradientFill (juce::ColourGradient (Colours::panelLight, 0.0f, 0.0f, Colours::panel, 0.0f, (float) head.getBottom(), false));
        g.fillRect (head);
        g.setColour (Colours::accent);
        g.fillRect (head.removeFromBottom (2));
        if (logo.isValid())
            g.drawImage (logo, juce::Rectangle<float> (28.0f, 20.0f, 64.0f, 64.0f), juce::RectanglePlacement::centred);
        g.setColour (Colours::text);
        g.setFont (uiFont (28.0f, true));
        g.drawText ("MIX AO VIVO", 110, 24, 480, 34, juce::Justification::centredLeft);
        g.setColour (Colours::textDim);
        g.setFont (uiFont (14.0f));
        g.drawText ("Rack de plugins para show ao vivo  -  versão "_t + appVersion, 110, 58, 480, 22, juce::Justification::centredLeft);

        auto body = getLocalBounds().withTrimmedTop (104).reduced (32, 22);
        auto line = [&] (const juce::String& t, float size, juce::Colour c, int h, bool bold = false)
        {
            g.setColour (c);
            g.setFont (uiFont (size, bold));
            g.drawFittedText (t, body.removeFromTop (h), juce::Justification::topLeft, 3, 1.0f);
        };

        switch (page)
        {
            case Page::welcome:
                line (updating ? "Atualizar o Mix Ao Vivo"_t : "Instalar o Mix Ao Vivo"_t, 19.0f, Colours::text, 30, true);
                line (updating ? "A versão "_t + installedVersion() + " já está instalada e será trocada pela "_t + appVersion
                                     + ". Seus shows e ajustes continuam."_t
                               : "Este assistente vai instalar o Mix Ao Vivo neste computador."_t,
                      14.0f, Colours::textDim, 40);
                line ("PASTA DE INSTALAÇÃO"_t, 12.0f, Colours::textDim, 20, true);
                break;
            case Page::working:
                line ("Instalando..."_t, 19.0f, Colours::text, 34, true);
                line ("Copiando o Mix Ao Vivo e criando os atalhos."_t, 14.0f, Colours::textDim, 30);
                break;
            case Page::done:
                line ("Pronto! O Mix Ao Vivo foi instalado."_t, 19.0f, Colours::on, 34, true);
                line ("Ele está no Menu Iniciar"_t + juce::String (installedDesktop ? " e na Área de Trabalho."_t : "."_t)
                          + " Para remover, use Configurações > Aplicativos > Aplicativos instalados."_t,
                      14.0f, Colours::textDim, 60);
                break;
            case Page::error:
                line ("Não foi possível concluir"_t, 19.0f, Colours::mute, 34, true);
                line (errorText, 14.0f, Colours::text, 90);
                break;
            case Page::unConfirm:
                line ("Remover o Mix Ao Vivo deste computador?"_t, 19.0f, Colours::text, 34, true);
                line ("Pasta: "_t + unDir.getFullPathName(), 13.0f, Colours::textDim, 26);
                line ("Os shows salvos em Documentos\\Mix Ao Vivo não são apagados."_t, 14.0f, Colours::textDim, 30);
                break;
            case Page::unWorking:
                line ("Removendo..."_t, 19.0f, Colours::text, 34, true);
                break;
            case Page::unDone:
                line ("O Mix Ao Vivo foi removido."_t, 19.0f, Colours::on, 34, true);
                line (errorText.isNotEmpty() ? errorText
                                             : "Obrigado por usar o Mix Ao Vivo."_t, 14.0f, Colours::textDim, 60);
                break;
        }

        if (page == Page::welcome)
        {
            g.setColour (Colours::textDim);
            g.setFont (uiFont (12.5f));
            g.drawFittedText ("Não precisa de administrador. Seus shows e ajustes ficam guardados à parte."_t,
                              32, 330, getWidth() - 64, 20, juce::Justification::centredLeft, 1, 1.0f);
        }
    }

    void resized() override
    {
        auto body = getLocalBounds().withTrimmedTop (104).reduced (32, 22);
        body.removeFromTop (30 + 40 + 20);
        auto row = body.removeFromTop (34);
        browseButton.setBounds (row.removeFromRight (110));
        row.removeFromRight (8);
        dirEditor.setBounds (row);
        body.removeFromTop (14);
        desktopBox.setBounds (body.removeFromTop (28).withWidth (400));
        launchBox.setBounds (body.removeFromTop (28).withWidth (400));

        auto b2 = getLocalBounds().withTrimmedTop (104).reduced (32, 22);
        b2.removeFromTop (34 + 26 + 30);
        settingsBox.setBounds (b2.removeFromTop (28));
        progressBar.setBounds (getLocalBounds().withTrimmedTop (104).reduced (32, 22).withTrimmedTop (80).removeFromTop (26));

        auto foot = getLocalBounds().removeFromBottom (68).reduced (32, 16);
        mainButton.setBounds (foot.removeFromRight (150));
        foot.removeFromRight (10);
        cancelButton.setBounds (foot.removeFromRight (120));
    }

    bool isBusy() const { return page == Page::working || page == Page::unWorking; }

public: // usados também pelo modo --snapshot
    bool uninstall = false, updating = false, hasPayload = false, installedDesktop = true;
    juce::File unDir;
    Payload payloadInfo;
    Page page = Page::welcome;
    juce::String errorText;
    juce::Image logo;
    double progress = 0.0;

    juce::TextEditor dirEditor;
    juce::TextButton browseButton { "ALTERAR..." }, mainButton { "INSTALAR" }, cancelButton { "CANCELAR" };
    juce::ToggleButton desktopBox { "Criar atalho na Área de Trabalho"_t }, launchBox { "Abrir o Mix Ao Vivo ao terminar" },
                       settingsBox { "Apagar também as configurações, o autosave e o histórico do app"_t };
    juce::ProgressBar progressBar { progress };
    std::unique_ptr<juce::FileChooser> chooser;

private:

    void browse()
    {
        chooser = std::make_unique<juce::FileChooser> ("Onde instalar o Mix Ao Vivo?",
                                                       juce::File (dirEditor.getText()).getParentDirectory());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc)
                              {
                                  if (fc.getResult() != juce::File())
                                      dirEditor.setText (normaliseDir (fc.getResult()).getFullPathName(), false);
                              });
    }

    void mainAction()
    {
        switch (page)
        {
            case Page::welcome:   askCloseAppThen ([this] { startInstall(); }); break;
            case Page::unConfirm: askCloseAppThen ([this] { startUninstall(); }); break;
            case Page::done:
                if (launchBox.getToggleState())
                    juce::File (dirEditor.getText()).getChildFile (appExe).startAsProcess();
                juce::JUCEApplication::getInstance()->systemRequestedQuit();
                break;
            default: juce::JUCEApplication::getInstance()->systemRequestedQuit(); break;
        }
    }

    void askCloseAppThen (std::function<void()> next)
    {
        if (mavCountProcesses (appExeW) == 0) { next(); return; }
        auto opts = juce::MessageBoxOptions()
                        .withIconType (juce::MessageBoxIconType::WarningIcon)
                        .withTitle ("O Mix Ao Vivo está aberto"_t)
                        .withMessage ("Ele será fechado para continuar. O show já fica salvo sozinho (autosave)."_t)
                        .withButton ("FECHAR E CONTINUAR")
                        .withButton ("CANCELAR")
                        .withAssociatedComponent (this);
        juce::AlertWindow::showAsync (opts, [next] (int r) { if (r == 1) next(); });
    }

    void startInstall()
    {
        auto dir = juce::File (dirEditor.getText().trim());
        if (! juce::File::isAbsolutePath (dirEditor.getText().trim()))
        {
            errorText = "A pasta de instalação não é válida."_t;
            showPage (Page::error);
            return;
        }
        dir = normaliseDir (dir);
        dirEditor.setText (dir.getFullPathName(), false);
        installedDesktop = desktopBox.getToggleState();
        showPage (Page::working);
        juce::Component::SafePointer<Wizard> safe (this);
        const bool desk = installedDesktop;
        juce::Thread::launch ([safe, dir, desk, this]
        {
            Payload p;
            juce::String err;
            if (! readPayload (p, true)) err = "Não foi possível ler o pacote do instalador."_t;
            else err = doInstall (p.zip, p.stubSize, dir, desk, progress);
            juce::MessageManager::callAsync ([safe, err]
            {
                if (safe == nullptr) return;
                safe->errorText = err;
                safe->showPage (err.isEmpty() ? Page::done : Page::error);
            });
        });
    }

    void startUninstall()
    {
        const bool wipe = settingsBox.getToggleState();
        showPage (Page::unWorking);
        juce::Component::SafePointer<Wizard> safe (this);
        const auto dir = unDir;
        juce::Thread::launch ([safe, dir, wipe, this]
        {
            const auto err = doUninstall (dir, wipe, progress);
            juce::MessageManager::callAsync ([safe, err]
            {
                if (safe == nullptr) return;
                safe->errorText = err;
                safe->showPage (Page::unDone);
            });
        });
    }

};

class MainWindow : public juce::DocumentWindow
{
public:
    MainWindow (const juce::String& title, Wizard* w)
        : DocumentWindow (title, Colours::background, DocumentWindow::closeButton | DocumentWindow::minimiseButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (w, true);
        setResizable (false, false);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }
    void closeButtonPressed() override
    {
        if (auto* w = dynamic_cast<Wizard*> (getContentComponent()); w != nullptr && w->isBusy()) return;
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }
};

} // namespace

// --------------------------------------------------------------------------------------------
class SetupApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "Instalador Mix Ao Vivo"; }
    const juce::String getApplicationVersion() override { return appVersion; }
    bool moreThanOneInstanceAllowed() override          { return true; }

    void initialise (const juce::String&) override
    {
        juce::LookAndFeel::setDefaultLookAndFeel (&theme);
        const auto args = getCommandLineParameterArray();
        auto opt = [&args] (const juce::String& name) -> juce::String
        {
            for (auto& a : args)
                if (a.startsWithIgnoreCase (name + "="))
                    return a.fromFirstOccurrenceOf ("=", false, false).unquoted();
            return {};
        };
        auto has = [&args] (const juce::String& name) { return args.contains (name, true); };
        const bool silent = has ("/S") || has ("--silent");

        if (has ("--pack"))
        {
            setApplicationReturnValue (pack (juce::File (opt ("--app")), juce::File (opt ("--out"))));
            quit();
            return;
        }

        if (opt ("--snapshot").isNotEmpty())
        {
            snapshots (juce::File (opt ("--snapshot")));
            quit();
            return;
        }

        if (has ("--uninstall"))
        {
            auto dir = opt ("--dir").isNotEmpty() ? juce::File (opt ("--dir")) : selfFile().getParentDirectory();
            // o desinstalador não consegue apagar a si mesmo: roda uma cópia na pasta temporária
            if (opt ("--dir").isEmpty())
            {
                auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("MixAoVivo-remover.exe");
                tmp.deleteFile();
                if (selfFile().copyFileTo (tmp))
                {
                    tmp.startAsProcess ("--uninstall \"--dir=" + dir.getFullPathName() + "\"" + (silent ? " /S" : ""));
                    quit();
                    return;
                }
            }
            else
            {
                tempUninstaller = true;
            }

            if (silent)
            {
                double p = 0;
                doUninstall (dir, has ("--remove-settings"), p);
                quit();
                return;
            }
            window = std::make_unique<MainWindow> ("Desinstalar Mix Ao Vivo", new Wizard (true, dir));
            return;
        }

        if (silent)
        {
            Payload p;
            if (! readPayload (p, true)) { setApplicationReturnValue (1); quit(); return; }
            auto dir = opt ("--dir").isNotEmpty() ? juce::File (opt ("--dir"))
                                                  : (existingInstallDir() != juce::File() ? existingInstallDir() : defaultInstallDir());
            double prog = 0;
            const auto err = doInstall (p.zip, p.stubSize, dir,
                                        // na atualização, mantém o atalho da Área de Trabalho só se ele já existia
                                        has ("--launch") ? desktopLink().existsAsFile() : ! has ("--no-desktop"),
                                        prog, has ("--launch"));
            if (err.isNotEmpty()) std::fprintf (stderr, "%s\n", err.toRawUTF8());
            if (err.isEmpty() && has ("--launch"))
                normaliseDir (dir).getChildFile (appExe).startAsProcess();
            setApplicationReturnValue (err.isEmpty() ? 0 : 2);
            quit();
            return;
        }

        auto* wiz = new Wizard (false, {});
        window = std::make_unique<MainWindow> ("Instalar Mix Ao Vivo", wiz);

        // teste automático da tela: --testgui=<pasta> clica em INSTALAR e grava a tela final em <pasta>.png
        if (const auto t = opt ("--testgui"); t.isNotEmpty())
        {
            wiz->dirEditor.setText (t, false);
            wiz->launchBox.setToggleState (false, juce::dontSendNotification);
            wiz->desktopBox.setToggleState (false, juce::dontSendNotification);
            juce::Component::SafePointer<Wizard> safe (wiz);
            juce::Timer::callAfterDelay (400, [safe] { if (safe != nullptr) safe->mainButton.triggerClick(); });
            auto shot = juce::File (t + ".png");
            pollTest = [this, safe, shot]
            {
                if (safe == nullptr) return;
                if (safe->isBusy() || safe->page == Wizard::Page::welcome) { juce::Timer::callAfterDelay (200, pollTest); return; }
                auto img = safe->createComponentSnapshot (safe->getLocalBounds());
                juce::FileOutputStream os (shot);
                os.setPosition (0); os.truncate();
                juce::PNGImageFormat().writeImageToStream (img, os);
                setApplicationReturnValue (safe->page == Wizard::Page::done ? 0 : 5);
                quit();
            };
            juce::Timer::callAfterDelay (600, pollTest);
        }
    }
    std::function<void()> pollTest;

    void shutdown() override
    {
        window = nullptr;
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        if (tempUninstaller)
            mavDeleteFileLater (selfFile().getFullPathName().toWideCharPointer());
    }

    void systemRequestedQuit() override { quit(); }
    void anotherInstanceStarted (const juce::String&) override {}

private:
    Theme theme;
    std::unique_ptr<MainWindow> window;
    bool tempUninstaller = false;

    void snapshots (const juce::File& folder)
    {
        folder.createDirectory();
        auto save = [&folder] (Wizard& w, const juce::String& name)
        {
            auto img = w.createComponentSnapshot (w.getLocalBounds(), true, 1.0f);
            juce::FileOutputStream os (folder.getChildFile (name + ".png"));
            os.setPosition (0);
            os.truncate();
            juce::PNGImageFormat().writeImageToStream (img, os);
        };
        {
            Wizard w (false, {});
            w.hasPayload = true;
            w.showPage (Wizard::Page::welcome);
            save (w, "1-boas-vindas");
            w.progress = 0.6;
            w.showPage (Wizard::Page::working);
            save (w, "2-instalando");
            w.showPage (Wizard::Page::done);
            save (w, "3-pronto");
            w.errorText = "Sem permissão para gravar em C:\\Program Files\\Mix Ao Vivo. Escolha outra pasta (por exemplo, a sugerida)."_t;
            w.showPage (Wizard::Page::error);
            save (w, "4-erro");
        }
        {
            Wizard w (true, defaultInstallDir());
            save (w, "5-desinstalar");
            w.showPage (Wizard::Page::unDone);
            save (w, "6-removido");
        }
    }
};

START_JUCE_APPLICATION (SetupApp)
