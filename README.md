# CTask

Biblioteca C11 para automação de desktop no Linux. Capture a tela ou abra um PNG, consulte pixels RGBA, extraia texto de uma região e envie eventos de teclado. A biblioteca inteira está em [ctask.h](ctask.h), incluindo a licença MIT.

## Primeiro programa

Copie `ctask.h` para o seu projeto. Defina `CTASK_IMPLEMENTATION` em **um único arquivo C**, antes da primeira inclusão. Nos outros arquivos basta incluir o header.

Salve como `exemplo.c`. Sem argumentos, o programa captura a tela. Com um caminho, ele lê o PNG indicado, inclusive em máquinas sem sessão gráfica.

```c
#define CTASK_IMPLEMENTATION
#include "ctask.h"
#include <stdio.h>

int main(int argc, char **argv) {
    ct_frame tela = {0};
    ct_pixel cor;
    ct_ocr *ocr = NULL;
    char *texto = NULL;
    ct_status erro = argc > 1 ? ct_load(&tela, argv[1])
                              : ct_capture(&tela, CTASK_SCREEN_AUTO);
    if (!erro) erro = ct_get_pixel(&tela, 0, 0, &cor);
    if (!erro) {
        printf("RGB #%02X%02X%02X\n", cor.r, cor.g, cor.b);
        erro = ct_ocr_open(&ocr, "por");
    }
    if (!erro) {
        ct_rect area = {0, 0, tela.width, tela.height};
        erro = ct_read_text(ocr, &tela, area, &texto);
    }
    if (erro) fprintf(stderr, "%s\n", ct_error(erro));
    else puts(texto);
    ct_free_text(texto);
    ct_ocr_close(ocr);
    ct_clear(&tela);
    return erro != CTASK_OK;
}
```

```sh
cc -std=gnu11 -Wall -Wextra exemplo.c -o exemplo -lpng -ltesseract
./exemplo imagem.png
```

Use os headers de desenvolvimento do Linux, libpng 1.6 com API simplificada e Tesseract com os modelos de idioma desejados. Confira os idiomas com `tesseract --list-langs`. Para C11 estrito use `-std=c11 -D_POSIX_C_SOURCE=200809L`. Para dispensar o OCR, remova as chamadas e os tipos de OCR, compile todos os arquivos com `-DCTASK_NO_OCR` e vincule apenas `-lpng`.

## Captura e teclado

Escolha ferramentas disponíveis no seu ambiente. A seleção automática consulta `XDG_SESSION_TYPE`, `WAYLAND_DISPLAY`, `XDG_CURRENT_DESKTOP` e os executáveis no `PATH`.

| Sessão | Captura em ordem de tentativa | Teclado |
| --- | --- | --- |
| X11 | scrot, import (ImageMagick), Spectacle, gnome-screenshot | xdotool ou ydotool |
| Wayland com KDE | Spectacle, grim, gnome-screenshot | ydotool |
| Wayland com GNOME | gnome-screenshot, Spectacle, grim | ydotool |
| Outros Wayland | grim, Spectacle, gnome-screenshot | ydotool |

A compatibilidade depende do compositor e das permissões. [grim](https://manpages.debian.org/trixie/grim/grim.1.en.html) requer suporte a screencopy. Alguns ambientes, especialmente GNOME Wayland, podem bloquear todas essas ferramentas. A v0.1.0 não implementa o portal de captura. Nesses casos, forneça um PNG autorizado com `ct_load`. Para escolher um programa específico, passe `CTASK_GRIM`, `CTASK_SPECTACLE`, `CTASK_GNOME`, `CTASK_SCROT` ou `CTASK_IMPORT`.

Para pressionar e soltar Enter na janela em foco, use a chamada abaixo. Verifique o foco antes de executar.

```c
ct_status resultado = ct_key(CTASK_INPUT_AUTO, KEY_ENTER, CTASK_TAP);
```

- Use códigos físicos `KEY_*` do Linux. Para segurar uma tecla, envie `CTASK_DOWN` e garanta `CTASK_UP` no mesmo backend, inclusive nos caminhos de erro.
- `CTASK_YDOTOOL` requer ydotool com ydotoold ativo, acesso ao socket e permissão do daemon para usar uinput. Execute seu programa como usuário comum.
- `CTASK_XDOTOOL` presume o mapeamento evdev padrão do Xorg (código Linux + 8, até 247). Em X11, o modo automático usa ydotool se o código exceder esse limite ou se xdotool estiver ausente. Uma falha após iniciar o comando pode ter gerado eventos parciais. A biblioteca não repete o envio.
- Os comandos são síncronos e executados sem shell. O limite por processo é de 10 segundos, configurável com `CTASK_TIMEOUT_MS`. O Spectacle pode precisar de mais 3 segundos para concluir o PNG. O programa deve permitir que a biblioteca aguarde os próprios processos filhos.

## Imagens e memória

Inicialize cada `ct_frame` com `{0}` e evite copiar a estrutura por valor. Uma captura ou leitura bem-sucedida substitui a imagem anterior. Em caso de erro, a imagem anterior continua disponível. Confira o retorno antes de automatizar uma ação. O limite é de 67.108.864 pixels por PNG.

As coordenadas começam em (0, 0) no canto superior esquerdo da imagem e usam pixels da captura, que podem diferir das coordenadas lógicas do desktop. `ct_rect` recebe x, y, largura e altura. Regiões fora da imagem retornam `CTASK_BOUNDS`.

Reutilize uma captura para várias leituras e uma instância de OCR por fluxo de execução. Libere cada texto UTF-8 com `ct_free_text`, o mecanismo com `ct_ocr_close` e a imagem com `ct_clear`. O retorno `CTASK_OK` vale zero. Para os demais códigos, use `ct_error`.

## Testes

Execute `./tests/check.sh` ou `CC=clang ./tests/check.sh`. A suíte precisa de ImageMagick, fontconfig, uma fonte sans e do modelo inglês do Tesseract. Ela cria um PNG temporário, executa OCR real e simula os comandos de captura e teclado em um PATH isolado. Não interage com sua área de trabalho.
