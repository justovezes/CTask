# Ctask Studio

Editor de macros programáveis para Linux, com suporte a X11 e Wayland. Grave uma sequência de ações, ajuste os pontos do mouse e combine teclado, leitura de pixels, OCR, condições e laços. O editor é feito em C++17 com Qt 6 Widgets e usa a [Ctask](https://github.com/justovezes/Ctask-Studio) para capturar a tela e executar as entradas.

![Editor do Ctask Studio](preview.png)

[Compilar](#compilar) · [Gravar uma macro](#gravar-uma-macro) · [Editar um trajeto](#percorrer-trajeto) · [Simular e executar](#simular-e-executar)

## Primeiro teste

1. Abra `./build/ctask-studio`. A sequência inicial contém uma pausa e a leitura do pixel central.
2. Clique em **Simular** e escolha [preview.png](preview.png). Confira o RGB e o hexadecimal no registro.
3. Use **Novo** para limpar a sequência. Adicione etapas pelo painel **Inserir etapa**, pelo menu **Inserir** ou pelo botão **Gravar**.
4. Selecione uma linha para editar suas propriedades. A próxima inserção entra logo depois dela. Salve com Ctrl+S e abra com Ctrl+O. Abrir um arquivo não inicia a execução.

## Gravar uma macro

Clique em **Gravar** ou pressione Ctrl+R. Escolha o modo, a tecla de parada e se deseja incluir pausas entre as etapas.

| Modo | O que fica na macro |
| --- | --- |
| **Simples** | Teclas, botões, rolagem e posições necessárias para clicar ou começar e terminar um arrasto. Os desvios entre esses pontos são descartados. |
| **Precisão** | Além das ações do modo simples, cria etapas **Percorrer trajeto** com posições e tempos. Conserva curvas, retornos e movimentos sem clique conforme o intervalo escolhido. |

A gravação geral identifica automaticamente as teclas de todas as janelas, incluindo letras e números. O indicador mostra **REC · Keys + mouse** ou **REC · Keys** quando o teclado está ativo. Evite digitar senhas durante a gravação. A captura isolada de trajeto continua sem identificar letras.

Clique em **Iniciar gravação**. O Studio minimiza quando a fonte de eventos está pronta e mostra o tipo de gravação no indicador. Use o programa de destino normalmente. Com o teclado disponível, **F8** encerra a gravação e traz as etapas para o editor. Você pode escolher outra tecla de F1 a F12 antes de começar ou restaurar a janela para parar. A tecla de parada fica fora da macro e pode também ser recebida pelo aplicativo em foco.

Em X11 ou com XWayland, o indicador compacto fica no canto superior esquerdo da tela principal. Ele mostra o tempo decorrido em minutos e segundos, a contagem e a tecla de parada. Deixa os cliques passarem, desaparece quando o ponteiro chega a 32 pixels e reaparece ao se afastar 48 pixels. Sem XWayland, o Studio usa a bandeja do sistema quando disponível.

O Studio lê a saída padrão de `libinput debug-events` durante a sessão. A entrada pode vir de qualquer janela. Evite digitar senhas ou dados pessoais. O Studio mantém os eventos convertidos em memória e não grava o fluxo bruto em disco. A macro salva em JSON contém as etapas em texto claro. Se o libinput ocultar uma tecla, selecione a etapa **Defina a tecla** e pressione a combinação correta no editor. A execução fica bloqueada enquanto houver teclas pendentes.

Cada gravação geral aparece em uma **pasta expansível**. Use a seta para ver as ações e selecione uma delas para editar suas propriedades. Selecione a pasta para renomear, mover, duplicar ou excluir a gravação inteira. Se iniciar outra gravação com uma ação da pasta selecionada, a nova pasta aparece depois da anterior. Não há limite fixo de etapas por gravação ou sequência. O tamanho prático depende da memória disponível.

No modo **Simples**, o ponteiro percorre uma linha reta até o destino em até 750 ms. Se o intervalo for de 1.200 ms, o Studio insere uma pausa de 450 ms e um movimento de 750 ms. Desmarcar **Incluir pausas entre etapas** descarta o excedente. Se dois eventos tiverem o mesmo horário, o movimento usa 150 ms.

No modo **Simples**, pressionar e soltar o botão no mesmo ponto em até 300 ms vira um clique. Acima desse tempo, a ação guarda a duração. A posição do ponteiro pode aparecer como uma etapa anterior. Um toque de teclado guarda a duração na própria etapa. Um modificador como Ctrl ou Shift envolvendo uma única tecla pode virar uma combinação. A opção de pausas controla os intervalos entre ações.

O modo **Precisão** mantém os eventos separados. O modo Simples também mantém eventos separados quando necessário para preservar sobreposições. Por exemplo, um arrasto em precisão pode produzir **Botão do mouse → Pressionar e manter**, **Percorrer trajeto** e **Botão do mouse → Soltar**. Se a gravação acabar com algo pressionado, o Studio acrescenta as solturas necessárias. Cada sessão dura até cinco minutos. Cada macro admite até 300 mil pontos de trajetória no total.

### Intervalo de digitação

Na etapa **Type text**, selecione **Type using keyboard** e ajuste **Interval between characters** de 0 a 600000 ms. O padrão é 45 ms, inclusive em macros antigas sem intervalo definido. Use 0 para desativar a pausa. A opção **Paste with Ctrl+V** ignora o intervalo.

### Quando o Linux nega acesso ao libinput

Na gravação geral, escolha **Autorizar esta gravação** se o Studio informar que o acesso foi negado. Confirme a solicitação na janela do Polkit. A autenticação é feita pelo sistema. O Studio não recebe sua senha.

Por padrão, o pedido mostra `/usr/bin/timeout` e vale para uma gravação. Para permitir que o Polkit reutilize a autenticação por um período curto, instale o componente opcional após compilar o Studio. Execute na raiz do projeto com a pasta de compilação `build`.

```sh
sudo cmake --install build --component studio-polkit
```

O componente instala `/usr/libexec/ctask-studio-reader` e `/usr/share/polkit-1/actions/org.ctask.studio.record.policy`. O Studio detecta esses arquivos ao solicitar acesso. A ação `org.ctask.studio.record` usa `auth_admin_keep` na sessão ativa. O Polkit determina a validade. **Outros processos da mesma sessão podem chamar esse leitor durante a autorização temporária.** Para desativar o recurso, remova os dois arquivos instalados.

O Studio continua pedindo sua confirmação para cada gravação. O leitor identifica teclas e usa `socat` para encerrar a comunicação quando você para ou fecha o Studio. Cada gravação dura até cinco minutos. O editor mantém as permissões normais do usuário e o CLI não solicita essa autorização.

Essa opção usa `pkexec`, o agente de autenticação do ambiente gráfico, `timeout`, `socat`, `setpriv`, `stdbuf` e `libinput`. Se preferir, escolha **Gravar só movimento** sem autorizar a leitura de eventos. Para gravar somente um trajeto nas propriedades da etapa, o Studio continua usando a alternativa sem privilégios.

### Quando o libinput não detecta o teclado

- **Só mouse** permite registrar movimentos, botões e rolagem se o mouse estiver disponível ao libinput. Para uma etapa de movimento, o Studio usa apenas o trajeto.
- **Só trajeto** usa a posição do ponteiro em X11 ou no KDE Wayland com `kdotool`. Ao gravar um movimento isolado, o Studio tenta essa opção automaticamente se o libinput não puder ler o mouse. Na gravação geral, o Studio oferece a alternativa antes de iniciar. A tabela recebe coordenadas absolutas da tela. Cliques, rolagem e teclas ficam de fora. A consulta ocorre no máximo a cada 5 ms em X11 ou 16 ms no KDE e pode demorar mais conforme o ambiente.
- **Só teclado** indica que a gravação geral encontrou um teclado sem um mouse acessível.

Escolha **Stop key** na janela de gravação. A execução usa a mesma tecla (F1 a F12, inicialmente F8). O Studio registra a tecla no KDE pelo KGlobalAccel, no X11 pelo XCB quando disponível, ou pelo portal de atalhos globais. O ambiente pode pedir confirmação ou atribuir outra combinação. Use o atalho exibido no indicador ou restaure a janela. O portal de atalhos não concede acesso às outras teclas.

### Percorrer trajeto

Para gravar **apenas o movimento**, insira **Mouse → Percorrer trajeto**, selecione a etapa e clique em **Gravar movimento**. Escolha o intervalo e a tecla de parada. Mova o mouse e pressione F8, ou a tecla escolhida. A nova lista substitui os pontos dessa etapa. Cliques e teclas ficam fora do trajeto. Parar sem mover o mouse preserva a lista anterior.

O **Intervalo de amostragem** está disponível tanto aqui quanto na gravação geral em modo Precisão. Ele define o tempo mínimo entre pontos durante o movimento. O primeiro e o último ponto são preservados.

| Intervalo | Resultado |
| --- | --- |
| 0 ms, Todos os eventos | Guarda cada evento de movimento relativo recebido, inclusive vários no mesmo milissegundo. |
| 10 ms | Cerca de 100 pontos por segundo de movimento contínuo, se o dispositivo fornecer eventos suficientes. |
| 50 ms | Cerca de 20 pontos por segundo, com uma lista menor e menos detalhes nas curvas. |

**Para montar o trajeto à mão**, clique em **+ Ponto**. Cada nova linha entra após a selecionada. Clique duas vezes em uma célula para alterar o tempo ou a posição. Os tempos são contados desde o início do trajeto, em ordem crescente ou igual. Use **Remover** para excluir um ponto. A prévia marca o início em verde e o fim em laranja.

- **Posições relativas ao início** são as posições acumuladas a partir de (0, 0). Por exemplo, os pontos (10, 0), (10, 20) e (0, 0) deslocam o ponteiro para a direita, depois para baixo e de volta à origem. A gravação de precisão usa esse formato. Uma etapa **Mover mouse** antes do trajeto permite fixar o ponto inicial.
- **Coordenadas da tela** interpreta a tabela como posições absolutas. Use valores não negativos. Trocar essa opção muda a interpretação dos números existentes.
- **Duração da reprodução** altera a velocidade do trajeto inteiro, preservando a proporção entre os tempos. Editar os tempos ou adicionar e remover pontos reajusta a duração ao último ponto. Desmarcar as pausas entre etapas mantém os tempos internos de cada trajeto.

O intervalo de amostragem não força a frequência do dispositivo. A aceleração, a escala, a latência das ferramentas e a taxa de eventos do mouse afetam a reprodução. Para uma linha reta entre dois pontos, continue usando **Arrastar mouse**.

## Editar etapas

Use Alt+↑ ou Alt+↓ para mover, Ctrl+D para duplicar e Delete na tabela para remover. Mover, duplicar ou excluir a abertura de um bloco inclui todas as suas etapas. Restaure painéis pelo menu **Exibir**. Para limpar a saída, use **Editar → Limpar registro**.

| Ação | Comportamento |
| --- | --- |
| Pausa | Espera de 1 ms a 10 minutos. |
| Pressionar tecla | A janela de captura abre assim que você insere a ação. Pressione a próxima tecla ou combinação. Para alterar, clique na tecla exibida nas propriedades. Para gravar um modificador sozinho, pressione e solte. Use 0 ms para um toque ou até 10 minutos para manter pressionada. |
| Manter tecla / Soltar tecla | Permite deixar a tecla pressionada enquanto outras etapas são executadas. |
| Digitar texto | Escreve o texto na janela em foco. Quebras de linha podem enviar Enter. O texto fica salvo em claro no JSON, com limite de 4096 bytes em UTF-8. |
| Botão do mouse | Clica, segura durante um tempo, mantém pressionado ou solta o botão escolhido. |
| Arrastar mouse | Pressiona o botão em A e solta em B. Em **Botão a segurar**, escolha **Nenhum botão** para percorrer o trajeto sem clicar. |
| Mover mouse | Move o ponteiro até o destino X/Y, sem clicar. Com 0 ms o movimento é imediato. |
| Deslocar mouse | Envia um deslocamento relativo em X e Y. |
| Percorrer trajeto | Reproduz a lista de pontos e tempos gravada ou digitada. |
| Rolar mouse | Gira a roda um passo para cima, baixo, direita ou esquerda. |
| Ler pixel | Mostra o RGB e o hexadecimal do centro, de um canto ou de uma coordenada X/Y. |
| Esperar cor | Avança quando cada canal RGB estiver dentro da tolerância configurada. |
| Ler texto | Extrai texto da região selecionada com o Tesseract. |
| Esperar texto | Procura uma sequência de caracteres sem diferenciar maiúsculas e minúsculas. |

Em **Selecionar pixel** ou **Selecionar região**, escolha **Na tela** para obter uma captura ou **No PNG** para configurar a ação com uma referência. Clique em um pixel ou arraste sobre um bloco de texto. A referência não é incorporada ao JSON. As coordenadas são pixels da captura completa e podem mudar com a escala e a disposição dos monitores.

O centro e os quatro cantos estão disponíveis em **Ler pixel**, **Esperar cor** e **Se cor**. O Studio recalcula a posição com a largura e a altura de cada captura. O canto superior esquerdo corresponde a (0, 0). O inferior direito usa a largura e a altura menos um. Escolher um ponto na tela ou em um PNG ativa as coordenadas manuais e copia a cor. Você pode voltar a um canto pelo seletor de posição e manter essa cor.

Em **Pressionar tecla**, uma letra minúscula aparece como `a` e a maiúscula como `Shift+A`. A inserção manual considera a letra que o Qt recebeu, inclusive com Caps Lock. A gravação geral registra as teclas físicas. Para reproduzir as mesmas letras, use o mesmo layout e estado inicial de Caps Lock da gravação. Para combinações inseridas manualmente, reproduza com Caps Lock desligado.

Em **Digitar texto**, o teclado depende do layout ativo. No Wayland, a digitação direta por uinput ou ydotool aceita apenas ASCII. Para acentos, use **Colar com Ctrl+V** em um aplicativo que aceite esse atalho. Essa opção substitui a área de transferência e exige wl-clipboard no Wayland ou xclip no X11. A simulação apenas registra o método e o tamanho do texto.

### Mouse

Em **Mover mouse**, informe apenas X e Y ou clique uma vez no destino em **Na tela** ou **No PNG**. A duração padrão é 0 ms. Para movimento gradual, o Studio consulta a posição inicial automaticamente no KDE Wayland ou X11. Nos demais ambientes Wayland, use 0 ms. Nos arquivos antigos, o ponto B passa a ser o destino.

Em **Arrastar mouse**, informe as coordenadas de A e B ou escolha **Na tela** ou **No PNG**. Clique uma vez em A e depois em outro ponto para marcar B. Também é possível arrastar entre os pontos. O botão direito reinicia a seleção e Esc cancela. Uma duração menor produz um movimento mais rápido. A precisão depende da escala, da latência e, no Wayland, da aceleração do ponteiro. Para uma referência, use uma imagem com as mesmas dimensões do ambiente de destino.

Em X11, a gravação consulta a posição do ponteiro pelo Qt. No KDE Wayland, usa o **kdotool** para consultar a posição lógica no KWin. Nos ambientes Wayland sem essa consulta, o Studio usa deslocamentos relativos do mouse. Inicie a reprodução na mesma posição que usou ao começar a gravar.

Em **Botão do mouse**, escolha o botão esquerdo, direito, central ou um dos dois laterais. A ação ocorre onde o ponteiro está.

- **Clicar** pressiona e solta.
- **Segurar por um tempo** espera a duração indicada em milissegundos antes de soltar.
- **Pressionar e manter** permite executar outras etapas enquanto o botão está pressionado. Insira **Soltar** para o mesmo botão na posição desejada.
- Ao terminar um ciclo, cancelar ou encontrar um erro, o Studio tenta liberar os botões que manteve pressionados. Para arrastar, use diretamente **Arrastar mouse**. A ação posiciona o ponteiro antes de pressionar.

### Selecionar com zoom

O seletor abre maximizado. Use a roda do mouse para ampliar a área sob o cursor ou os botões de zoom da barra de ferramentas. **Ajustar** (Ctrl+0) mostra a imagem inteira e **100%** (Ctrl+1) volta ao tamanho original. Para navegar, arraste com o botão central ou ative **Deslocar** e arraste com o esquerdo. Desative **Deslocar** para selecionar.

A barra inferior mostra X, Y e a cor. O zoom preserva as coordenadas originais e o ponto A. Ao concluir, fechar a janela ou pressionar Esc, você volta ao editor. Cancelar mantém os valores anteriores.

### Tolerância de cor

**Ler pixel**, **Se cor** e **Esperar cor** aceitam tolerância de 0% a 100%, ajustável pelo controle deslizante ou pelo campo numérico. O Studio compara cada canal RGB separadamente. A diferença máxima em qualquer canal é a porcentagem de 255, arredondada para baixo. O alfa é ignorado.

- **0%** exige RGB idêntico.
- **10%** permite até 25 níveis de diferença por canal. Para vermelho `#FF0000`, a cor `#E61900` passa e `#E51900` fica de fora.
- **100%** aceita qualquer cor.

Para usar o resultado mais tarde, marque **Comparar com uma cor** em **Ler pixel**, escolha a cor, a tolerância e uma variável. O Studio guarda 1 se houver correspondência e 0 se a cor for diferente. Por exemplo, use **Se número → A = 1** para agir sobre a última leitura sem capturar de novo. Desmarque a opção para apenas registrar a cor. Para testar e agir imediatamente, insira **Se cor**.

## Condições e laços

Cada clique no painel insere uma etapa logo depois da linha selecionada. **Se cor**, **Se texto** e **Se número** criam um bloco com **Senão** e **Fim**.

1. Selecione a linha **Se** e insira as ações para o caso verdadeiro.
2. Selecione **Senão** e insira as ações para o caso falso. Pode deixar esse trecho vazio.
3. Selecione **Fim** para continuar fora da condição.

**Se cor** testa igualdade ou diferença considerando a tolerância de cada canal RGB. **Se texto** verifica se uma região contém ou não um trecho, ignorando maiúsculas e minúsculas. Esses testes fazem uma leitura por passagem. Uma falha de captura ou OCR interrompe a execução com uma mensagem de erro.

**Repetir** executa o bloco de 1 a 1.000 vezes. **Sair do laço** sai do laço mais interno. **Encerrar** termina a sequência inteira. Para repetir até que uma condição seja atendida, insira um **Se** dentro de **Repetir** e coloque **Sair do laço** no ramo verdadeiro. Inclua uma pausa no ramo falso para controlar o intervalo de consulta.

Os blocos podem ser aninhados. Mover, duplicar ou remover uma linha de abertura inclui o bloco inteiro. A execução para ao ultrapassar 100 mil passos dentro de laços, contando também os marcadores visitados.

### Variáveis e leituras

**Alterar variável** define ou soma um valor em A até H. Para subtrair, some um valor negativo. As variáveis começam em zero, persistem entre ciclos e aceitam valores de −1 trilhão a 1 trilhão. **Se número** compara uma variável com um valor usando =, ≠, <, ≤, > ou ≥.

A origem do valor pode ser uma constante, outra variável, um canal RGB da última leitura de pixel ou um inteiro reconhecido na última região de OCR. A região deve conter apenas um inteiro de 32 bits com sinal opcional. Uma leitura ausente ou inválida interrompe a sequência. Para comparar várias leituras, guarde cada resultado em uma variável antes de capturar de novo.

### Exemplo pronto

Abra [exemplos/cantos.json](exemplos/cantos.json), clique em **Simular** e escolha [preview.png](preview.png). O exemplo tenta encontrar uma cor próxima de branco no canto superior esquerdo até três vezes. Quando encontra, lê o canto inferior direito, guarda o vermelho em A e sai do laço. Se A for maior que 128, lê o centro. Caso contrário, lê o canto inferior esquerdo. Confira os caminhos no registro. O exemplo não envia teclas.

O Studio abre arquivos JSON das versões 1 a 4. Salva no formato 4 quando há novas ações ou teclas pendentes e mantém o formato 3 para sequências compatíveis. A conversão das tolerâncias antigas preserva a diferença máxima em níveis RGB. Use **Salvar como** para manter uma cópia compatível com o editor anterior.

## Esperas

**Esperar cor** e **Esperar texto** interrompem a execução quando o tempo limite se esgota. Na simulação, todas as leituras usam o mesmo PNG. Em execução real, cada tentativa faz uma nova captura. Uma operação externa em andamento pode terminar depois do limite configurado.

## Simular e executar

**Simular** percorre um ciclo sem controlar o teclado, o mouse ou a área de transferência. Ignora esperas de tempo e usa o mesmo PNG para todas as leituras. Confira a ordem das ações no registro antes da execução real.

Revise as etapas, configure o número de repetições e escolha o tempo para colocar o aplicativo de destino em foco. **Executar** minimiza o Studio. O Studio pede confirmação para enviar teclas ou texto, substituir a área de transferência ou mover o mouse. A entrada vai para a janela que estiver em foco no momento do envio.

**Para interromper, restaure a janela do Studio.** O botão **Parar** e Esc também funcionam com o Studio em foco. Use F8 ou a tecla escolhida na janela de gravação. O registro mostra o atalho global confirmado. Se o sistema não o atribuir, restaure a janela. O cancelamento aguarda a operação atual terminar e tenta soltar os botões e teclas mantidos pela macro. As imagens de referência ficam fora da sequência.

## Compilar

Requer CMake 3.20+, compiladores de C11 e C++17, Qt 6.4+ Widgets e DBus, pkg-config, libpng, Tesseract e a pasta irmã `CtaskAPI`. No Fedora, instale as dependências de compilação e os dados de idioma com

```sh
sudo dnf install gcc gcc-c++ cmake ninja-build pkgconf-pkg-config qt6-qtbase-devel kernel-headers libpng-devel tesseract-devel tesseract-langpack-por tesseract-langpack-eng
```

Execute os comandos abaixo dentro de `CtaskStudio`. Para compilar tudo, consulte o [guia principal](../README.md).

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/ctask-studio
```

### Ferramentas de execução

| Recurso | X11 | Wayland |
| --- | --- | --- |
| Gravar eventos | libinput e stdbuf | libinput e stdbuf |
| Consultar posição | Qt | kdotool no KDE ou deslocamento relativo |
| Enviar comandos | xdotool | uinput ou ydotool 1.x com ydotoold |
| Capturar a tela | scrot, ImageMagick ou ferramenta do ambiente | Portal XDG ScreenCast com PipeWire, Python 3, PyGObject e GStreamer com os componentes pipewiresrc, videoconvert e appsink |
| Colar texto | xclip | wl-clipboard |

Para gravar, o libinput precisa ter acesso aos dispositivos de entrada na sessão do usuário. Se a gravação não começar, consulte o registro do Studio e confira se `libinput` e `stdbuf` estão instalados. O acesso de leitura para gravação é independente da autorização para enviar eventos por `/dev/uinput`. O Studio não altera permissões e deve ser executado como usuário comum.

No Wayland, o portal pode pedir a seleção de um monitor. Se o portal estiver indisponível, a Ctask pode recorrer ao Spectacle, grim ou gnome-screenshot conforme o ambiente. A simulação com PNG dispensa as ferramentas de captura e entrada.

## Testes

```sh
ctest --test-dir build --output-on-failure
```

A suíte usa o Qt em modo offscreen, gera um PNG, lê pixels, reconhece texto em inglês e valida o JSON, as condições, o cancelamento e a repetição. Os testes também verificam os modos de gravação, o intervalo de amostragem, a tecla de parada, a edição manual da tabela e a reprodução de trajetos. Comandos externos e eventos de entrada são simulados em um diretório temporário. Nenhuma tecla é enviada ao desktop pelos testes.
