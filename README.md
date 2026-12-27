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

Use `CTASK_SCREEN_AUTO` e `CTASK_INPUT_AUTO`. Instale **uma ferramenta de captura compatível e uma de teclado** na sessão em que seu programa vai rodar. Se você só abre PNGs, nenhuma delas é necessária. Para consultar sua sessão, execute `echo "$XDG_CURRENT_DESKTOP $XDG_SESSION_TYPE"`.

| Ambiente | Captura, em ordem de tentativa | Teclado |
| --- | --- | --- |
| KDE Plasma em Wayland | Spectacle, grim | ydotool |
| GNOME em Wayland | gnome-screenshot, se permitido | ydotool |
| Sway, Hyprland e outros Wayland | grim, Spectacle, gnome-screenshot | ydotool |
| KDE Plasma em X11 | Spectacle, scrot, ImageMagick, gnome-screenshot | xdotool ou ydotool |
| GNOME em X11 | gnome-screenshot, scrot, ImageMagick, Spectacle | xdotool ou ydotool |
| XFCE, Cinnamon, MATE, LXQt, i3 e outros X11 | scrot, ImageMagick, Spectacle, gnome-screenshot | xdotool ou ydotool |

A CTask procura executáveis no `PATH`. Para ImageMagick tenta `import` e, se ausente, `magick import`. Para fixar uma ferramenta de captura use `CTASK_GRIM`, `CTASK_SPECTACLE`, `CTASK_GNOME`, `CTASK_SCROT` ou `CTASK_IMPORT`. A seleção automática considera o tipo de sessão, as variáveis de Wayland e o nome do desktop, inclusive nomes compostos como `ubuntu:GNOME`.

**Limites do Wayland.** [grim](https://manpages.debian.org/trixie/grim/grim.1.en.html) precisa do protocolo screencopy. O [Spectacle](https://github.com/KDE/spectacle/blob/master/src/Platforms/PlatformLoader.cpp) usa KWin em Wayland e pode usar XCB em X11 quando compilado com esse suporte. Instalá-lo em GNOME Wayland não resolve uma restrição do Mutter. Se `gnome-screenshot` estiver indisponível ou bloqueado nessa sessão, use `ct_load` com um PNG autorizado. A CTask não se conecta diretamente ao D-Bus. Os utilitários podem usar os serviços do desktop internamente.

**Diagnóstico.** `CTASK_MISSING` indica que a ferramenta não foi encontrada. `CTASK_FAILED` indica que o comando falhou. Confira as mensagens do executável no terminal e, no caso de ydotool, verifique se o daemon está acessível. Depois de um timeout a biblioteca interrompe as tentativas.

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

Execute `./tests/check.sh` ou `CC=clang ./tests/check.sh`. A suíte precisa de ImageMagick, fontconfig, uma fonte sans e do modelo inglês do Tesseract. Ela cria um PNG temporário, executa OCR real e simula os comandos de captura e teclado em um PATH isolado. A suíte verifica os nove ambientes da tabela, as alternativas quando um comando falta ou falha e a ausência de repetição após falha de teclado. Não interage com sua área de trabalho. Os testes simulados verificam a escolha e os argumentos dos comandos. A captura e o teclado reais dependem de validação em cada sessão.
