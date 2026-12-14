// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

// Mac: quando o app roda como ajudante (--describe lê um plugin, --checkupdate testa a atualização),
// ele não pode aparecer no Dock. Isto roda antes do main(), antes de o JUCE criar o app.
#import <Cocoa/Cocoa.h>
#include <crt_externs.h>
#include <cstring>

__attribute__ ((constructor)) static void mavHideHelperFromDock()
{
    const int argc = *_NSGetArgc();
    char** argv = *_NSGetArgv();
    for (int i = 1; i < argc; ++i)
    {
        if (argv[i] != nullptr && (std::strncmp (argv[i], "--describe=", 11) == 0 || std::strncmp (argv[i], "--checkupdate=", 14) == 0))
        {
            @autoreleasepool
            {
                [[NSApplication sharedApplication] setActivationPolicy: NSApplicationActivationPolicyProhibited];
            }
            return;
        }
    }
}
