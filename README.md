# UnrealClaude

![Unreal Engine](https://img.shields.io/badge/Unreal%20Engine-5.8-313131?style=flat&logo=unrealengine&logoColor=white)
![C++](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat&logo=c%2B%2B&logoColor=white)
![Plataformas](https://img.shields.io/badge/Plataformas-Win64%20%7C%20Linux%20%7C%20macOS-0078D6?style=flat&logo=windows&logoColor=white)
![Claude Code](https://img.shields.io/badge/Claude%20Code-Integra%C3%A7%C3%A3o-D97757?style=flat&logo=anthropic&logoColor=white)
![MCP](https://img.shields.io/badge/MCP-20%2B%20ferramentas-8A2BE2?style=flat)
![Licença](https://img.shields.io/badge/Licen%C3%A7a-MIT-green?style=flat)

**Integração da CLI do Claude Code com o Unreal Engine 5.8** — tenha assistência de programação com contexto integrado da documentação do UE 5.8 diretamente no editor.

> **Plataformas compatíveis:** Windows (Win64), Linux e macOS (Apple Silicon). Compatível com o Claude Opus 4.7 e a versão correspondente do Claude Code.

## Visão geral

O UnrealClaude integra a [CLI do Claude Code](https://docs.anthropic.com/en/docs/claude-code) diretamente ao Editor do Unreal Engine 5.8 e executa um servidor MCP para permitir o acesso de outros agentes de programação.

**Principais recursos:**

- **Integração nativa com o editor** — painel de chat acoplado ao editor, respostas transmitidas em tempo real, chamadas de ferramentas agrupadas e blocos de código formatados.
- **Servidor MCP** — mais de 20 ferramentas do Model Context Protocol para manipular atores, editar Blueprints, gerenciar níveis, materiais, entradas e muito mais.
- **Contexto dinâmico do UE 5.8** — a ponte MCP carrega documentação precisa da API do UE 5.8 sob demanda.
- **Edição de Blueprints** — crie e modifique Blueprints, Animation Blueprints e máquinas de estado. Esse recurso ainda tem limitações; use com cautela.
- **Gerenciamento de níveis** — abra e crie níveis e modelos de mapas programaticamente.
- **Gerenciamento de assets** — pesquise assets e consulte dependências e referenciadores.
- **Fila de tarefas assíncronas** — operações demoradas não expiram por tempo limite.
- **Execução de scripts** — com sua autorização, o Claude pode escrever, compilar (por meio do Live Coding) e executar scripts.
- **Persistência de sessões** — o histórico de conversas é preservado entre sessões do editor.
- **Contexto do projeto** — coleta automaticamente informações do projeto (módulos, plugins e assets) e pode inspecionar as viewports do editor.
- **Autenticação do Claude Code** — não é necessário gerenciar uma chave de API separadamente.

## Pré-requisitos

### 1. Instale a CLI do Claude Code

```bash
npm install -g @anthropic-ai/claude-code
```

### 2. Autentique-se no Claude Code

```bash
claude auth login
```

Uma janela do navegador será aberta para autenticação com sua conta Anthropic (assinatura Claude Pro/Max) ou para configurar o acesso à API.

### 3. Verifique a instalação

```bash
claude --version
claude -p "Olá, você consegue me ver?"
```

## Instalação

Consulte a categoria **Editor** no navegador de plugins do editor. Talvez seja necessário rolar a lista para encontrá-la caso a busca não a exiba.

### Etapa 1: clone e compile

Este plugin precisa ser compilado a partir do código-fonte para sua plataforma e versão do Unreal Engine. Não há binários pré-compilados.

1. Clone este repositório, incluindo o submódulo da ponte MCP:
   ```bash
   git clone --recurse-submodules https://github.com/SilvaneiMartins/MartinsUrealClaude.git
   ```
   Se você já clonou sem `--recurse-submodules`, execute:
   ```bash
   cd MartinsUrealClaude
   git submodule update --init
   ```

2. Compile o plugin:

   **Windows:**
   ```bash
   Engine\Build\BatchFiles\RunUAT.bat BuildPlugin -Plugin="PATH\TO\UnrealClaude\UnrealClaude.uplugin" -Package="OUTPUT\PATH" -TargetPlatforms=Win64
   ```

   **Linux:**
   ```bash
   Engine/Build/BatchFiles/RunUAT.sh BuildPlugin -Plugin="/path/to/UnrealClaude/UnrealClaude.uplugin" -Package="/output/path" -TargetPlatforms=Linux
   ```

   **macOS:**
   ```bash
   Engine/Build/BatchFiles/RunUAT.sh BuildPlugin -Plugin="/path/to/UnrealClaude/UnrealClaude.uplugin" -Package="/output/path" -TargetPlatforms=Mac
   ```

### Etapa 2: instale o plugin

Copie o plugin compilado para a pasta de plugins do seu projeto ou da sua instalação do Unreal Engine.

> **Importante:** não clone este repositório diretamente em `YourProject/Plugins/`. O plugin está na subpasta `UnrealClaude/` (a que contém `UnrealClaude.uplugin`), enquanto a raiz do repositório também contém documentação que o Unreal não deve examinar. Copie somente essa subpasta para `YourProject/Plugins/UnrealClaude/UnrealClaude.uplugin` e regenere os arquivos do projeto.

**Opção A: plugin do projeto (recomendado)**

Copie o resultado da compilação para a pasta `Plugins` do projeto:

```text
YourProject/
├── Content/
├── Source/
└── Plugins/
    └── UnrealClaude/
        ├── Binaries/
        ├── Source/
        ├── Resources/
        ├── Config/
        └── UnrealClaude.uplugin
```

**Opção B: plugin do Unreal Engine (todos os projetos)**

Copie o plugin para a pasta de plugins da instalação do Unreal Engine:

**Windows:**
```text
C:\Program Files\Epic Games\UE_5.8\Engine\Plugins\Marketplace\UnrealClaude\
```

**Linux:**
```text
/path/to/UnrealEngine/Engine/Plugins/Marketplace/UnrealClaude/
```

#### Atualizar uma cópia existente

Para projetos que usam o plugin por cópia, em `Plugins/UnrealClaude`, há um script para Windows. Com o editor fechado, rode no PowerShell, na raiz deste repositório:

```powershell
powershell -ExecutionPolicy Bypass -File Tools\AtualizarPlugin.ps1 -Projeto C:\Projetos\MeuJogo -Compilar
```

Ele copia o plugin, deixa `Source/` idêntica à deste repositório e apaga `Binaries/` e `Intermediate/` da cópia. Alterações feitas direto na `Source/` do projeto são perdidas. O `CLAUDE.md` do plugin e o `node_modules` da ponte são mantidos. Sem `-Compilar`, a compilação fica por sua conta.

### Etapa 3: instale as dependências da ponte MCP

Esta etapa é necessária para as ferramentas de Blueprint e a integração com o editor:

```bash
cd <PluginPath>/UnrealClaude/Resources/mcp-bridge
npm install
```

### Etapa 4: inicie o editor

Inicie o editor. O plugin será carregado automaticamente.

### Etapa 5 (opcional): use com a CLI ou o aplicativo do Claude

1. Inicie o Claude Code ou a CLI do Claude e aponte-o para a instalação do UnrealClaude.
2. Depois de confirmar que está tudo pronto, reinicie somente o Claude Code ou a CLI para que as alterações sejam aplicadas.

## Início rápido no macOS (Apple Silicon)

Para obter instruções completas, consulte [INSTALL_MAC.md](INSTALL_MAC.md).

1. **Instale o Node.js e a CLI do Claude Code:**
   ```bash
   brew install node
   npm install -g @anthropic-ai/claude-code
   claude
   ```
2. **Instale o plugin** na pasta `Plugins/` do projeto.
3. **Instale as dependências da ponte MCP:**
   ```bash
   cd YourProject/Plugins/UnrealClaude/Resources/mcp-bridge
   npm install
   ```
4. **Inicie o editor** e abra **Tools > Claude Assistant**.

## Início rápido no Windows

Para obter instruções completas de instalação e compilação, consulte [INSTALL_WINDOWS.md](INSTALL_WINDOWS.md).

1. **Instale os pré-requisitos:** Unreal Engine 5.8, Visual Studio 2022 com as ferramentas C++, Git para Windows e Node.js 18 ou superior.
2. **Clone o repositório** com `git clone --recurse-submodules`.
3. **Instale as dependências MCP** com `npm install` em `UnrealClaude\Resources\mcp-bridge`.
4. **Copie a pasta `UnrealClaude`** para a pasta `Plugins` do seu projeto, gere os arquivos do Visual Studio e compile como **Development Editor / Win64**.
5. **Abra o painel** no editor em **Tools > Claude Assistant**.

## Início rápido no Linux (Rocky/Fedora)

Para obter instruções completas, consulte [INSTALL_LINUX.md](INSTALL_LINUX.md).

1. **Instale as bibliotecas:**
   ```bash
   sudo dnf install -y nss nspr mesa-libgbm libXcomposite libXdamage libXrandr alsa-lib pciutils-libs libXcursor atk at-spi2-atk pango cairo gdk-pixbuf2 gtk3
   ```
2. **Instale o suporte à área de transferência:**
   ```bash
   sudo dnf install -y wl-clipboard   # Wayland
   sudo dnf install -y xclip          # alternativa para X11
   ```
3. **Configure o Wayland:**
   ```bash
   export SDL_VIDEODRIVER=wayland
   export UE_Linux_EnableWaylandNative=1
   ```
4. **Compile e inicie o editor:**
   ```bash
   ./UnrealEditor -vulkan
   ```

## Uso

### Abrir o painel do Claude

No menu do editor, selecione **Tools → Martins Unreal Claude**, ou pressione `Ctrl+Shift+Y` em qualquer lugar do Level Editor. O atalho pode ser trocado em **Editor Preferences → Keyboard Shortcuts → Unreal Claude**.

### Ajuda dentro do editor

O botão **Ajuda**, na barra do painel (**?** com o painel estreito), abre uma janela com perguntas e respostas sobre o que cada botão, menu e comando faz. Clique numa pergunta para ver a resposta, ou use a busca no topo, que ignora acentos. A janela pode ficar aberta enquanto você usa o editor.

As mudanças de cada versão estão no [CHANGELOG.md](CHANGELOG.md).

### Exemplos de solicitações

```text
Como criar um Actor Component personalizado em C++?

Qual é a melhor maneira de implementar um sistema de vida usando o GAS?

Explique o World Partition e como configurar o streaming para um mundo aberto.

Escreva uma função BlueprintCallable que gere partículas em uma posição.

Como usar corretamente TObjectPtr<> em vez de ponteiros brutos no UE 5.8?
```

### Atalhos de entrada

| Atalho | Ação |
|--------|------|
| `Enter` | Envia a mensagem |
| `Shift+Enter` | Insere uma nova linha |
| `Escape` | Cancela a solicitação atual |

Exemplos de pedidos que funcionam bem com o contexto do editor:

- "Apertei Play e deu erro. Leia o Output Log, encontre a causa no código e me explique."
- "Procure erros e warnings no Output Log desta sessão e agrupe por causa."
- "O editor travou. Analise o último crash em Saved/Crashes."
- "Compile o projeto com o Build.bat e me diga o que está quebrado." Esse demora alguns minutos, e o editor precisa estar fechado se for compilar o módulo do jogo.

### O que vai junto com a mensagem

Acima do texto, a linha de chips mostra o contexto da próxima mensagem. Passe o mouse sobre um chip para ver o que ele envia:

- **Unreal Engine** e **Projeto** vão com todas as mensagens: o prompt de boas práticas do Unreal e um resumo do projeto. O **×** desliga o chip, que vira **+ Unreal Engine** / **+ Projeto** para religar. O mesmo ajuste está em **Opções → Contexto**, e a escolha fica salva para o projeto.
- **Seleção**, **Log**, **Blueprint** e os erros do Live Coding/PIE são anexos só da próxima mensagem. O **×** remove o anexo.
- As imagens aparecem como miniaturas logo acima, com o seu próprio **X**.

### Usar a seleção do editor como contexto

Selecione atores no nível e/ou assets no Content Browser e clique em **Usar seleção** na caixa de mensagem. Um chip como `Seleção: 3 atores, 1 asset` aparece acima do texto. Passe o mouse sobre ele para ver exatamente o que será enviado, ou clique em `×` para descartar. Na próxima mensagem, o Claude recebe o nome, a classe, o transform, a pasta e os componentes de cada ator, além do caminho e do tipo de cada asset. Assim você pode escrever coisas como "alinhe estes atores no eixo X".

### Blueprint aberto como contexto

Com um Blueprint aberto no editor, aparece acima do texto um chip laranja **+ Incluir BP_Porta**, sempre do Blueprint que você usou por último. Clicar nele anexa um resumo, que também aparece ao passar o mouse sobre o chip:

- o caminho, para o Claude consultar nós e pinos com a ferramenta `blueprint_query`;
- o tipo, a classe pai e o status, se houver erros de compilação ou alterações não compiladas;
- os componentes, as variáveis (com o tipo e o valor padrão) e as funções;
- cada grafo com o número de nós e os eventos.

Assim, "por que a porta não abre?" já chega com o Blueprint certo. O comando `/blueprint` faz o mesmo.

### Pedir ajuda com erros

O plugin acompanha o Output Log enquanto o editor está aberto e guarda os erros e warnings mais recentes.

- **Anexar log**, na caixa de mensagem, envia esses erros como contexto da próxima pergunta. Aparece um chip como `Log: 2 erros, 4 warnings`; passe o mouse sobre ele para ver o texto. Mensagens repetidas são agrupadas, por exemplo "Accessed None" a cada frame.
- Quando o **Live Coding** falha, aparece uma notificação **Pedir ajuda ao Claude**. Ela abre o chat com os erros do compilador, tirados do log do UnrealBuildTool, e uma pergunta sugerida.
- Quando um **teste do jogo (PIE)** termina com erros ou warnings de Blueprint, como "Accessed None", aparece a mesma notificação com os erros daquela sessão de jogo.

Nada é enviado sozinho: você revisa a pergunta e aperta Enviar. As notificações podem ser desligadas em **Project Settings → Plugins → Unreal Claude → Errors**.

### Arrastar e soltar na caixa de mensagem

| O que você arrasta | O que acontece |
|--------------------|----------------|
| Imagens PNG, JPG ou BMP do Explorer | São anexadas à mensagem, como no botão **+ Imagem** |
| Outros arquivos do Explorer (`.cpp`, `.h`, logs...) | O caminho completo entra no texto para o Claude ler |
| Assets ou pastas do Content Browser | Entra uma referência como `Asset /Game/Blueprints/BP_Porta.BP_Porta (Blueprint)` |
| Atores do Outliner | Entra uma referência como `Ator Porta (StaticMeshActor)`, que as ferramentas MCP reconhecem |

### Menções com @

Digite `@` seguido de parte de um nome para abrir uma lista acima da caixa de mensagem com:

- **Aberto:** assets abertos em algum editor, como o Blueprint que você está editando;
- **Ator:** atores do nível aberto, buscados pelo nome ou pela classe (`@PointLight`);
- **Asset:** assets do projeto em `/Game`, a partir do segundo caractere digitado.

As setas escolhem, **Enter** ou **Tab** insere, e **Esc** fecha. A busca ignora maiúsculas e minúsculas e mostra primeiro os nomes que começam com o que você digitou. O `@nome` é trocado pela mesma referência do arrastar e soltar. Um `@` grudado em outra palavra, como num e-mail, não abre a lista.

### Comandos com /

Digite `/` no começo da caixa de mensagem para ver os comandos. Eles rodam no editor e não são enviados ao Claude:

| Comando | O que faz |
|---------|-----------|
| `/ajuda` | Lista os comandos no chat |
| `/modelo <modelo>` | Troca o modelo: `padrão`, `opus`, `sonnet`, `haiku`, `fable` |
| `/esforço <nível>` | Troca o esforço: `padrão`, `low`, `medium`, `high`, `xhigh`, `max` (também aceita `baixo`, `médio`, `alto`...) |
| `/capturar [pergunta]` | Anexa uma captura do viewport (o do PIE, se estiver rodando); com uma pergunta, já envia |
| `/log` | Anexa os erros e warnings recentes do Output Log, como o botão **Anexar log** |
| `/seleção` | Anexa os atores e assets selecionados, como o botão **Usar seleção** |
| `/somenteleitura` | Liga ou desliga o [modo somente leitura](#modo-somente-leitura) |
| `/blueprint` | Anexa um resumo do Blueprint aberto (veja [Blueprint aberto como contexto](#blueprint-aberto-como-contexto)) |
| `/exportar` | Salva a conversa como Markdown (veja [Exportar para Markdown](#exportar-para-markdown)) |
| `/nova` | Começa uma nova conversa |
| `/limpar` | Limpa o chat e o contexto da conversa |

As setas escolhem, **Enter** roda o comando (em `/modelo` e `/esforço`, mostra as opções), **Tab** só completa e **Esc** fecha. Os nomes ignoram maiúsculas e acentos (`/esforco` funciona) e também aceitam os nomes em inglês (`/model`, `/effort`, `/new`, `/clear`...). Um texto que não é comando, como `/Game/Maps/Principal`, vai para o Claude normalmente. `/modelo`, `/esforço`, `/log` e `/seleção` funcionam mesmo enquanto o Claude responde.

### Regenerar e editar a última mensagem

Depois que o Claude termina de responder, aparecem dois botões ao lado de **Copiar**:

- **Regenerar**, na última resposta do Claude: pede outra resposta para a mesma mensagem, com o mesmo contexto e as mesmas imagens. Também serve para tentar de novo depois de um erro ou de parar a resposta.
- **Editar**, na sua última mensagem: tira a mensagem e a resposta do chat e devolve o texto, as imagens e os anexos para a caixa de mensagem, para você ajustar e enviar de novo. Se a caixa já tiver um rascunho, o painel pergunta antes de substituí-lo.

Nos dois casos, a troca antiga sai do histórico da conversa, então o Claude não a vê na próxima mensagem. O que ele já alterou no editor não é desfeito: use **Ctrl+Z** para isso. Os botões aparecem só para mensagens enviadas no painel aberto, não para conversas abertas pelo **Histórico**.

Cada bloco de código nas respostas também tem o seu **Copiar**, no canto superior direito do bloco, que copia só o código, sem as crases nem o nome da linguagem.

## Recursos

### Histórico de conversas

Cada conversa é salva automaticamente em `Saved/UnrealClaude/Conversations/`, um arquivo JSON por conversa, com título (tirado da primeira mensagem), data e modelo usado. No menu **Histórico** do painel:

- clique numa conversa para abri-la. As próximas mensagens continuam a partir dela, com o contexto carregado;
- use o **×** para excluir uma conversa, que pede confirmação;
- **Abrir pasta das conversas** mostra os arquivos no Explorer.

**Assuntos:** para organizar, use **Histórico → + Novo assunto...** (por exemplo Animação, Personagem, UI). A conversa atual vai para o assunto criado, e você pode trocá-la em **Assunto desta conversa**. Com pelo menos um assunto, o Histórico mostra um submenu por assunto, e as conversas sem assunto ficam em **Geral**. **Excluir assunto** devolve as conversas dele para Geral, sem apagar nenhuma. A lista de assuntos fica em `Conversations/topics.txt`.

**Tamanho do texto:** os botões **A−** e **A+** na barra do painel mudam só o texto das respostas do Claude. A escolha fica salva para o projeto.

**Tema claro ou escuro:** as cores do painel seguem o tema do editor (**Editor Preferences → Appearance → Theme**). Com um tema de fundo claro, o chat usa a paleta clara; com o tema padrão, a escura. Ao trocar de tema com o painel aberto, a caixa de mensagem muda na hora e as mensagens são redesenhadas com as novas cores, ou logo depois da resposta em andamento. Alguns textos da barra superior só mudam ao reabrir o painel.

**Nova conversa** e **Limpar chat** começam uma conversa nova sem apagar as anteriores. **Opções → Restaurar última conversa** reabre a mais recente. Se o projeto tiver o `session.json` das versões antigas, ele é movido automaticamente para o histórico.

### Conversas em abas

**Nova conversa** e o **Histórico** abrem cada conversa numa aba, no topo do chat. A faixa de abas só aparece com mais de uma conversa aberta. O texto e os anexos ainda não enviados ficam guardados na aba, e o **×** fecha a aba sem apagar a conversa. O Claude responde uma conversa por vez, então a troca espera a resposta em andamento terminar. As abas não são reabertas junto com o editor.

### Tokens e custo

A barra de status mostra os tokens consumidos pela conversa aberta e o valor equivalente na API. Passe o mouse para ver a divisão entre entrada, cache e saída. Com assinatura Pro ou Max esse valor não é cobrado: serve só de referência. O total fica salvo com a conversa.

### Exportar para Markdown

**Opções → Exportar para Markdown** (ou o comando `/exportar`) salva a conversa atual em `Saved/UnrealClaude/Exports/`, num arquivo como `20261224-154000-como-abro-a-porta.md`. O arquivo tem o título, o projeto, o modelo, o assunto e a data, seguidos das mensagens na ordem do chat. Anexos como seleção e log aparecem só pelo nome (`[Anexado: ...]`), sem o conteúdo enviado ao Claude. A notificação que aparece tem **Abrir arquivo** e **Mostrar na pasta**. Para exportar uma conversa antiga, abra-a pelo **Histórico** antes.

### Contexto do projeto

O UnrealClaude coleta automaticamente informações sobre:

- Módulos de código-fonte e suas dependências
- Plugins habilitados
- Configurações do projeto
- Assets recentes
- Instruções personalizadas em `CLAUDE.md`

### Desfazer o que o Claude fez

Tudo o que o Claude altera no editor durante uma resposta do chat (criar, mover ou excluir atores, mudar propriedades, materiais e assets) vira **um único passo de desfazer**. Um `Ctrl+Z` desfaz a resposta inteira, e o histórico em **Edit → Undo History** mostra a entrada como `Claude: <sua pergunta>`.

- Respostas que só consultam o projeto não criam entrada de desfazer.
- Fora do painel (Quick Ask ou outro cliente MCP), cada ferramenta vira um passo separado.
- Abrir outro nível apaga o histórico de desfazer da Unreal, como acontece normalmente no editor.
- Enquanto o Claude está respondendo, o `Ctrl+Z` fica bloqueado, e o que você alterar no editor nesse intervalo entra no mesmo passo.

### Execução de scripts

O Claude pode escrever e executar scripts Python, comandos de console e scripts do Editor Utility, além de compilar C++ por meio do Live Coding. Cada execução depende de uma **caixa de diálogo de permissão**, negada por padrão. Consulte **Aprovação automática da execução de scripts** em [Configuração](#configuração).

### Modo somente leitura

Para o Claude só investigar, sem mexer em nada, ligue **Opções → Contexto → Somente leitura** ou use `/somenteleitura`. Com o modo ligado:

- **Ferramentas do editor:** ele só recebe as de consulta (listar atores, consultar Blueprints, buscar assets, ler o log, capturar o viewport). As que alteram o nível ou os assets ficam escondidas e, se forem chamadas mesmo assim (inclusive por `task_submit` ou por outro cliente MCP), são recusadas antes de rodar.
- **Ferramentas do Claude Code:** fica só com `Read`, `Grep` e `Glob`. `Write`, `Edit` e `Bash` vão em `--disallowedTools`.
- **Avisos:** o Claude é avisado do modo e explica o que mudaria, em vez de tentar. Um chip laranja **Somente leitura** fica na linha de anexos enquanto o modo está ligado, e o **×** dele desliga.

A escolha fica salva para o projeto.

### Aprovação de ações destrutivas

Antes de ações difíceis de reverter, o Claude pede a sua aprovação com **Permitir**, **Permitir sempre nesta sessão** ou **Negar**:

- excluir atores (`delete_actors`);
- excluir, renomear, mover ou reimportar assets, e alterar propriedades de assets (ferramenta `asset`). Excluir, renomear e mover mexem em arquivos no disco e **não podem ser desfeitos com Ctrl+Z**;
- alterar parâmetros de Material Instance ou trocar materiais de Skeletal Mesh, o que afeta todos os atores que usam o asset;
- executar scripts e comandos de console;
- criar, editar ou substituir arquivos do projeto (ferramentas Write, Edit, MultiEdit e NotebookEdit do Claude Code). Veja [Prévia de diff](#prévia-de-diff-das-edições-de-arquivo);
- executar comandos no terminal (Bash), com o comando completo no diálogo.

Arquivos e terminal passam por um hook `PreToolUse` do Claude Code: antes de cada chamada, o CLI envia o pedido ao editor em `http://localhost:3000/claude/permission` e espera a sua resposta. Se o editor não responder, a ação é bloqueada. A configuração do hook é gerada em `Saved/UnrealClaude/permission-hook.json` a cada mensagem. Os hooks do Claude Code rodam no bash, então no Windows é preciso ter o Git Bash instalado, como o próprio Claude Code já exige.

### Prévia de diff das edições de arquivo

Quando o Claude vai editar ou criar um arquivo (`.cpp`, `.h`, `.ini`, `.uproject`...), o diálogo mostra a diff da mudança:

- O plugin aplica a edição numa cópia do arquivo como ele está agora e compara linha por linha.
- As linhas removidas aparecem em vermelho e as adicionadas em verde, com o número da linha antes e depois, e três linhas de contexto em volta de cada trecho.
- No topo vem o caminho e o total, por exemplo `Source/CityMartins/Porta.cpp    +4  −1 linhas`.

Os botões são **Aplicar**, **Aplicar sempre nesta sessão** e **Descartar**. Descartar avisa o Claude de que você recusou a edição. Se a edição não bater com o arquivo atual (o trecho a trocar não existe mais, por exemplo), o diálogo explica o motivo e mostra o texto antigo e o novo, como antes.

"Permitir sempre nesta sessão" vale até você fechar o editor, separado por tipo de ação. Por exemplo, permitir scripts Python não permite C++. Fechar o diálogo no X conta como **Negar**, e o Claude é avisado para não repetir a ação.

> **Observação — ferramentas de script e console ficam ocultas por padrão.** A ponte MCP não anuncia ao modelo `execute_script`, `run_console_command`, `cleanup_scripts` nem `get_script_history`. Essas ferramentas avançadas ficam desativadas nas versões publicadas para que o modelo use as ferramentas estruturadas do editor e para manter a lista de ferramentas enxuta. Ainda é possível chamá-las pelo nome exato, e toda execução continua sujeita à caixa de diálogo de permissão do C++. Para disponibilizá-las ao modelo, remova esses nomes de `HIDDEN_TOOL_NAMES` em `Resources/mcp-bridge/tool-router.js`. **`run_console_command` pode acessar o interpretador Python (`py …`); removê-la da lista de ocultas permite a execução de código arbitrário. Habilite-a somente em ambientes confiáveis.**

### Servidor MCP

O plugin inclui um servidor do Model Context Protocol (MCP) com mais de 20 ferramentas que expõem funcionalidades do editor ao Claude e a ferramentas externas. Por padrão, o servidor MCP usa a porta 3000 e é iniciado automaticamente quando o editor é carregado.

**Categorias de ferramentas:**

- **Atores** — cria, move, exclui, inspeciona e altera propriedades de atores.
- **Gerenciamento de níveis** — abre níveis, cria níveis a partir de modelos e lista os modelos disponíveis.
- **Blueprints** — cria e modifica Blueprints, variáveis, funções, nós e pinos.
- **Animation Blueprints** — edita máquinas de estado, estados, transições, condições e operações em lote.
- **Assets** — pesquisa assets e consulta dependências e referenciadores com paginação.
- **Personagens** — configura personagens, ajustes de movimento e consultas de dados.
- **Materiais** — opera em materiais e instâncias de materiais.
- **Enhanced Input** — gerencia ações de entrada e contextos de mapeamento.
- **Interface (UMG)** — cria Widget Blueprints e monta a hierarquia do designer (veja abaixo).
- **Dados** — cria e edita Data Tables e Data Assets de qualquer struct ou classe (veja abaixo).
- **Niagara** — cria sistemas de efeitos a partir de templates e ajusta os parâmetros expostos (veja abaixo).
- **Sequencer** — cria Level Sequences com keyframes e cortes de câmera (veja abaixo).
- **PCG** — lê e edita grafos PCG e gera o resultado no nível (veja abaixo).
- **Landscape** — pinta as camadas de material do terreno (veja abaixo).
- **Live Coding** — compila o C++ do projeto com o editor aberto e devolve os erros do compilador (veja abaixo).
- **Utilitários** — oferece comandos de console, Output Log, captura da viewport e execução de scripts.
- **Fila de tarefas assíncronas** — executa em segundo plano operações demoradas.

#### Widget Blueprints (UMG)

A ferramenta `widget` (domínio `widget` do roteador `unreal_ue`) monta telas no designer de UMG. Assim você pode pedir coisas como "crie um menu de pausa com o título Pausado e os botões Continuar e Sair, centralizado na tela". As operações são:

| Operação | O que faz |
|---|---|
| `create` | Cria o Widget Blueprint (padrão em `/Game/UI`) com um painel raiz, `CanvasPanel` por padrão. |
| `get_tree` | Mostra a hierarquia com tipos, textos e slots. |
| `add_widget` | Adiciona `TextBlock`, `Button`, `Image`, `VerticalBox`, `HorizontalBox`, `Overlay`, `Border`, `SizeBox`, `ScrollBox`, `ProgressBar`, `Slider`, `CheckBox`, `EditableTextBox`, `Spacer` ou outro Widget Blueprint dentro de um painel. Um `text` num `Button` cria o rótulo dele. |
| `set_widget` | Altera texto, tamanho da fonte, cor, visibilidade, imagem, porcentagem e qualquer outra propriedade pelo nome. |
| `remove_widget` | Remove o widget e os filhos dele. |

O layout depende do painel pai. Dentro de um `CanvasPanel` valem `position`, `size`, `anchors` (por exemplo `center` ou `stretch`), `alignment`, `auto_size` e `z_order`. Dentro de caixas, `Overlay`, `Border` e `Button` valem `padding`, `h_align`, `v_align` e `fill`. Cada alteração compila o Widget Blueprint e pode ser desfeita com Ctrl+Z. O asset fica modificado no editor, sem salvar no disco, como nas outras ferramentas de Blueprint.

#### Data Tables e Data Assets

A ferramenta `data` (domínio `data` do roteador `unreal_ue`) trabalha com qualquer struct de linha, nativa ou User Defined Struct, e com qualquer classe de Data Asset. Assim você pode pedir coisas como "crie uma tabela de armas com Espada, Arco e Lança e preencha dano e alcance", ou "dobre o dano de todas as armas".

| Operação | O que faz |
|---|---|
| `create_table` | Cria a Data Table (padrão em `/Game/Data`) para uma struct derivada de `FTableRowBase` ou uma User Defined Struct. |
| `get_table` | Lista as colunas com o tipo e as linhas com os valores, até 100 linhas por padrão ou só as pedidas em `row_names`. |
| `set_row` | Cria a linha, se ela não existir, e altera só as colunas passadas. |
| `remove_row` / `rename_row` | Remove ou renomeia uma linha. |
| `create_data_asset` | Cria um Data Asset de uma subclasse de `UDataAsset` ou `UPrimaryDataAsset`, nativa ou Blueprint, já com valores. |
| `get_data_asset` / `set_data_asset` | Lê ou altera as propriedades editáveis. |

Os valores usam o formato de texto do Unreal, por exemplo `12.5`, `True`, `(X=1,Y=2,Z=0)`, um caminho de asset ou o nome de um enum. Números, booleanos, listas e objetos JSON também são aceitos. Como nas outras ferramentas, as alterações podem ser desfeitas com Ctrl+Z e não são salvas no disco.

#### Niagara

A ferramenta `niagara` (domínio `niagara` do roteador `unreal_ue`) cobre o caminho mais comum de efeitos: partir de um template, ajustar os parâmetros expostos (`User.*`) e colocar no nível. Assim você pode pedir coisas como "crie uma explosão laranja a partir do template e coloque na frente da porta".

| Operação | O que faz |
|---|---|
| `list_templates` | Lista os templates de sistema que vêm com o engine, ou os sistemas de uma pasta. |
| `create_system` | Copia um template ou sistema existente para o projeto, em `/Game/VFX` por padrão. |
| `get_parameters` | Mostra os parâmetros de usuário com tipo e valor. Num ator do nível, mostra também os overrides dele. |
| `set_parameters` | Com `system_path`, muda o valor padrão no asset. Com `actor_name`, sobrescreve o valor só naquele ator. |
| `spawn_system` | Coloca um ator Niagara com o sistema numa posição do nível. |

Os parâmetros aceitos são `float`, `int`, `bool`, vetores de 2 a 4 componentes, posição, cor (`{r,g,b,a}` ou `"#RRGGBB"`) e referência a asset. Data interfaces e a edição dos emissores e módulos ficam de fora: para isso, abra o sistema no editor do Niagara. A ferramenta exige o plugin Niagara, que já vem ativo por padrão no UE 5.

#### Sequencer

A ferramenta `sequencer` cria Level Sequences e anima atores do nível. Os tempos são em segundos.

| Operação | O que faz |
|---|---|
| `create_sequence` | Cria uma Level Sequence, em `/Game/Cinematics` por padrão, com duração e quadros por segundo. |
| `get_sequence` | Mostra a duração, os atores, os tempos dos keyframes de cada trilha e os cortes de câmera. |
| `set_range` | Muda a duração ou os quadros por segundo. |
| `add_actor` / `remove_actor` | Coloca um ator na sequência ou o retira com as trilhas dele. |
| `add_keyframes` | Cria keyframes de posição, rotação, escala, visibilidade e lente (`fov` ou `focal_length`). Um keyframe no mesmo tempo é substituído. |
| `add_camera_cut` | Mostra uma câmera a partir de um tempo. |
| `place_in_level` | Coloca no nível o ator que toca a sequência no jogo. |

Áudio, animação de personagens, eventos e renderização do vídeo ficam de fora.

#### PCG

A ferramenta `pcg` trabalha com grafos de geração procedural.

| Operação | O que faz |
|---|---|
| `create_graph` / `get_graph` | Cria um grafo, em `/Game/PCG` por padrão, ou lista os nós, pinos e ligações dele. Com `node`, mostra as configurações de um nó. |
| `list_node_types` | Lista os tipos de nó disponíveis. |
| `add_node` / `set_node` / `remove_node` | Adiciona, configura ou remove um nó. |
| `connect` / `disconnect` | Liga ou desliga dois nós, com checagem de tipo e de ciclos. |
| `spawn_volume` | Coloca um PCG Volume com o grafo no nível. |
| `generate` / `cleanup` / `get_status` | Gera, limpa ou consulta o resultado de um ator com componente PCG. |

A ferramenta exige o plugin PCG, que já vem ativo por padrão no UE 5.8. Como ele é uma dependência, fica ativo também em projetos que o tinham desligado.

#### Landscape

A ferramenta `landscape` pinta as camadas de material do terreno. Ela não esculpe a altura.

| Operação | O que faz |
|---|---|
| `get_info` | Lista os terrenos do nível, com limites, camadas de pintura e edit layers. |
| `get_weights` | Mostra o peso de cada camada numa posição. |
| `paint_layer` | Pinta ou apaga uma camada num círculo ou no terreno inteiro, com força e suavização da borda. |

Pintar uma camada com mistura por peso reduz as outras, como no modo exclusivo do pincel do editor. Uma camada nunca usada precisa de um asset Layer Info, que só é criado se `create_layer_info` for pedido. Com World Partition, só a área carregada é pintada.

#### Live Coding

A ferramenta `live_coding` faz o mesmo que **Ctrl+Alt+F11**: compila o C++ do projeto e aplica o resultado no editor aberto. Depois de editar arquivos `.cpp`, o Claude a chama sozinho e lê o resultado. Se a compilação falhar, ele recebe os erros do compilador, tirados do log do UnrealBuildTool, corrige o código e compila de novo. Nessas compilações não aparece a notificação **Pedir ajuda ao Claude**, porque os erros já chegam para ele.

A operação `status` informa se o Live Coding está disponível, ligado ou compilando. Mudanças na estrutura das classes ou nas macros de reflexão (novo `UPROPERTY`, `UFUNCTION`, `UCLASS`, construtores) não funcionam pelo Live Coding. Nesses casos o Claude pede que você feche o editor e compile pela IDE. A ferramenta só existe no editor para Windows e fica bloqueada no modo somente leitura.

Para consultar a documentação completa das ferramentas MCP, incluindo parâmetros, exemplos e detalhes da API, acesse o repositório da [ponte MCP do UnrealClaude](https://github.com/SilvaneiMartins/ue5-mcp-bridge-martins).

#### Sistema de contexto dinâmico do UE 5.8

A ponte MCP inclui um carregador de contexto dinâmico com documentação precisa da API do UE 5.8 sob demanda. Use `unreal_get_ue_context` para consultar categorias (como animação, Blueprint, Slate, ator, assets e replicação) ou pesquisar por palavras-chave. O estado do contexto aparece na saída de `unreal_status`.

## Configuração

### Configurações do projeto

Em **Project Settings → Plugins → Unreal Claude**:

- **Aprovação automática da execução de scripts** (desativada por padrão) — quando ativada, todo script Python, C++, de console ou Editor Utility iniciado pela ponte MCP ou pelo chat integrado é executado sem exibir a caixa de diálogo de permissão. Cada execução aprovada automaticamente gera uma entrada `LogUnrealClaude` com seu tipo e descrição para manter o registro de auditoria. Esse recurso foi pensado para fluxos de trabalho confiáveis com MCP ou agentes, nos quais a confirmação de cada script gera atrito. **Ative-o somente em máquinas e projetos cujos clientes conectados sejam confiáveis.**
- **Aprovação automática de ferramentas destrutivas** (desativada por padrão) — pula o diálogo de aprovação das ações listadas em [Aprovação de ações destrutivas](#aprovação-de-ações-destrutivas). Cada aprovação automática também fica registrada em `LogUnrealClaude`.
- **Verificar atualizações do Claude Code** (ativada por padrão) — cerca de 20 segundos depois de o editor abrir, compara `claude --version` com a última versão publicada no npm (`@anthropic-ai/claude-code`). Se a sua estiver atrás, aparece um aviso com **Atualizar** (abre um terminal com `claude update`) e **Não avisar desta versão**. A versão também aparece no menu da conta, na barra do painel.
- **Verificar atualizações do plugin** (ativada por padrão) — cerca de 30 segundos depois de o editor abrir, compara a versão do `UnrealClaude.uplugin` com a última release publicada no GitHub, no repositório indicado pelo `DocsURL` do `.uplugin`. Se houver uma versão nova, aparece um aviso com **Ver novidades** (abre a página da release) e **Não avisar desta versão**. A versão do plugin também aparece no menu da conta. Enquanto o repositório não tiver releases publicadas, nada é mostrado.
- **Aprovação automática de edições e comandos do Claude Code** (desativada por padrão) — deixa o Claude criar e editar arquivos e rodar comandos de terminal sem perguntar, como era antes. Vale a partir da próxima mensagem.
- **Modelo padrão** e **Esforço padrão** (vazios por padrão) — o modelo (`opus`, `sonnet`, `haiku`, `fable`) e o nível de esforço usados quando o seletor do chat está em **Padrão**. Assim a equipe inteira começa com a mesma escolha, e cada pessoa ainda pode trocar no chat. O seletor mostra, por exemplo, "Modelo: Padrão do projeto (Sonnet)". Vazio usa o padrão do próprio Claude Code.

A configuração é salva em `Config/DefaultEditor.ini`, na seção `[/Script/UnrealClaude.UnrealClaudeSettings]`, e vai para o controle de versão junto com o projeto.

### Configurações locais

Em **Project Settings → Plugins → Unreal Claude (Local)** ficam as opções que dependem da máquina. Elas são salvas por usuário em `Saved/Config/<plataforma>/EditorPerProjectUserSettings.ini` e não vão para o controle de versão:

- **Idioma do painel** (português por padrão) — veja [Idioma do painel](#idioma-do-painel).
- **Caminho do Claude Code CLI** — use quando o `claude` está instalado num lugar que o plugin não encontra sozinho. Vazio procura nos locais do instalador nativo e do npm e no `PATH`. Um caminho que não existe é ignorado, com um aviso no Output Log.
- **Porta do servidor MCP** (3000 por padrão) — troque se outro programa já usa a porta. Vale depois de reiniciar o editor. A ponte MCP e o hook de aprovação usam a porta nova automaticamente. Se você configurou o MCP à mão em outro cliente (um `.mcp.json` com `UNREAL_MCP_URL`, por exemplo), atualize lá também.

### Idioma do painel

Os textos do plugin (painel, menus, aprovações, avisos, ajuda e comandos com `/`) podem ficar em **português** ou **inglês**. Escolha em **Opções → Idioma do painel** ou em **Project Settings → Plugins → Unreal Claude (Local)**. A troca vale na hora e só para você.

A opção não depende do idioma do editor e não o altera. O Claude responde no idioma em que você escreve. As mensagens que já estão no chat não são traduzidas, e as próprias páginas de configuração do plugin continuam em inglês.

**Para quem altera o código:** os textos são escritos em português, com `LOCTEXT` (namespace `UnrealClaude`) ou `CLAUDE_TEXT` (quando o resultado é um `FString`), e a tradução fica em `ClaudeLanguageTexts.cpp`. Os testes `UnrealClaude.Language` falham se faltar uma tradução ou se o texto em português mudar só no código.

### Prompts de sistema personalizados

Você pode ampliar o contexto integrado do UE 5.8 criando um arquivo `CLAUDE.md` na raiz do projeto:

```markdown
# Contexto do meu projeto

## Arquitetura
- Este é um jogo de sobrevivência multiplayer
- Usa o modelo Dedicated Server
- Usa GAS para todas as habilidades

## Padrões de código
- Sempre use UPROPERTY para acesso pelo Blueprint
- Prefixe interfaces com I (IInteractable)
- Use GameplayTags para identificar habilidades
```

### Ferramentas permitidas

Por padrão, o plugin permite que o Claude use: `Read`, `Write`, `Edit`, `Grep`, `Glob` e `Bash`. Você pode alterar essa lista em `ClaudeSubsystem.cpp`:

```cpp
Config.AllowedTools = { TEXT("Read"), TEXT("Grep"), TEXT("Glob") }; // Somente leitura
```

## Como funciona

1. O usuário envia uma solicitação pelo widget do editor.
2. O plugin reúne o contexto do UE 5.8 e as informações do projeto.
3. O plugin executa `claude -p --skip-permissions --append-system-prompt "..." "sua solicitação"`.
4. O Claude Code é executado com a pasta do projeto como diretório de trabalho.
5. A resposta é capturada e exibida no painel de chat.
6. A conversa é salva para sessões futuras.

### Comando equivalente no terminal

```bash
cd "C:\YourProject"
claude -p --skip-permissions \
  --allowedTools "Read,Write,Edit,Grep,Glob,Bash" \
  --append-system-prompt "Você é especialista em desenvolvimento com Unreal Engine 5.8..." \
  "Como criar um GameMode personalizado?"
```

## Solução de problemas

### “Claude CLI não encontrada”

1. Verifique se o Claude está instalado: `claude --version`
2. Confira se ele está no `PATH`: `where claude`
3. Reinicie o Unreal Editor após a instalação.

### “Autenticação necessária”

Execute `claude auth login` em um terminal para se autenticar.

### Respostas lentas

O Claude Code é executado na pasta do projeto e pode ler arquivos para obter contexto. Projetos grandes podem demorar mais na primeira resposta.

A quantidade de plugins globais do Claude Code também pode afetar o desempenho (por exemplo, Superpowers, ralp-loop e context7). O contexto injetado por esses plugins pode aumentar o tempo de resposta em mais de três minutos.

### O plugin não compila

Verifique se você está usando o Unreal Engine 5.8. As plataformas compatíveis são Windows (Win64), Linux e macOS.

### O servidor MCP não inicia

Verifique se a porta 3000 (ou a definida em **Unreal Claude (Local)**) está disponível. Se outro programa a usa, troque a porta nas [configurações locais](#configurações-locais). O servidor MCP registra mensagens em `LogUnrealClaude`.

### Ferramentas MCP indisponíveis ou ferramentas de Blueprint sem funcionar

Se o Claude informar que as ferramentas MCP estão nas instruções, mas não aparecerem na lista de funções:

1. **Instale as dependências da ponte MCP.** A causa mais comum é a ausência dos pacotes do npm:
   ```bash
   cd YourProject/Plugins/UnrealClaude/Resources/mcp-bridge
   npm install
   ```
2. **Verifique se o servidor HTTP está em execução.** Com o editor aberto, teste:
   ```bash
   curl http://localhost:3000/mcp/status
   ```
   A resposta deve conter um JSON com informações do projeto.
3. **Confira o Output Log.** Procure mensagens `LogUnrealClaude`:
   - `MCP Server started on http://localhost:3000` — o servidor está em execução.
   - `Registered X MCP tools` — as ferramentas foram carregadas.
4. **Reinicie o editor** após instalar as dependências do npm.

### Solicitação travada

O novo watchdog deve alertar sobre solicitações travadas após 60 segundos. Verifique se todos os arquivos estão no disco e desative serviços de sincronização, como OneDrive e Dropbox, para os arquivos do projeto.

### Depuração da ponte MCP

A ponte MCP também está disponível como [repositório independente](https://github.com/SilvaneiMartins/ue5-mcp-bridge-martins) e possui uma suíte de testes Vitest. Para investigar problemas na ponte (lista de ferramentas, tradução de parâmetros ou injeção de contexto), execute os testes separadamente:

```bash
cd path/to/ue5-mcp-bridge
npm install
npm test
```

Os testes verificam a ponte sem exigir que o Unreal Editor esteja em execução.

### Testes de automação do plugin

O plugin tem cerca de 380 testes de automação, todos com o prefixo `UnrealClaude`. Eles cobrem o leitor do stream NDJSON do CLI (`UnrealClaude.Runner.StreamJson`), a busca das menções com `@` (`UnrealClaude.Composer.Mentions`), os comandos com `/` (`UnrealClaude.Composer.Commands`), o resumo do Blueprint aberto (`UnrealClaude.Composer.OpenBlueprint`), o modo somente leitura (`UnrealClaude.ReadOnlyMode`), a prévia de diff (`UnrealClaude.FileDiff`), a ferramenta de Widget Blueprints (`UnrealClaude.MCP.Tools.Widget`), a de Data Tables e Data Assets (`UnrealClaude.MCP.Tools.Data`), a de Niagara (`UnrealClaude.MCP.Tools.Niagara`), as de Sequencer, PCG e Landscape (`UnrealClaude.MCP.Tools.Scene`), a de Live Coding (`UnrealClaude.MCP.Tools.LiveCoding`), o histórico, o consumo e a exportação da conversa (`UnrealClaude.Session`), as abas (`UnrealClaude.ConversationTabs`), os blocos de código do Markdown (`UnrealClaude.Markdown.CodeBlocks`), a formatação inline do Markdown (`UnrealClaude.Markdown.Inline`), a montagem da linha de comando com `--model`, `--effort` e o hook de aprovação (`UnrealClaude.Runner.CommandLine`), a verificação de versão do CLI (`UnrealClaude.CliVersion`) e a do plugin (`UnrealClaude.PluginVersion`), as configurações (`UnrealClaude.Settings`), a paleta clara e escura com checagem de contraste (`UnrealClaude.Theme`), a janela de ajuda (`UnrealClaude.Help`), a validação de parâmetros e as ferramentas MCP (`UnrealClaude.MCP.*`).

No editor, abra **Tools → Session Frontend → Automation** e filtre por `UnrealClaude`. Para rodar sem abrir janela, com o editor fechado:

```bash
UnrealEditor-Cmd.exe "C:/caminho/Projeto.uproject" -ExecCmds="Automation RunTests UnrealClaude; Quit" -unattended -nullrhi -nosplash -nosound -abslog="testes.log"
```

O código de saída é 0 quando todos passam. No log, procure por `Result={Fail}`.

### Compilação automática no GitHub

O workflow `.github/workflows/build-plugin.yml` compila o plugin com `RunUAT BuildPlugin`. A Unreal não existe nos servidores do GitHub, então é preciso usar um computador seu:

1. No GitHub, abra **Settings → Actions → Runners → New self-hosted runner** e siga os passos no Windows que tem a Unreal 5.8. Adicione a etiqueta `unreal` ao runner.
2. Em **Settings → Secrets and variables → Actions → Variables**, crie `UNREAL_RUNNER` com o valor `true`. Sem ela, os pushes não disparam a compilação.
3. Se a engine não estiver em `C:\Program Files\Epic Games\UE_5.8`, crie também `UE_ROOT` com a pasta.

Depois disso, cada push na `main` que mexer no plugin compila. Em **Actions → Compilar plugin → Run workflow** dá para rodar na hora. O workflow não roda em pull requests, porque num repositório público isso permitiria executar código de outras pessoas no seu computador.

## Contribuição

Sinta-se à vontade para criar um fork e adaptar o projeto às suas necessidades. Algumas áreas que podem ser aprimoradas:

- [x] Suporte a Linux (agradecimentos a [@bearyjd](https://github.com/bearyjd))
- [x] Suporte a macOS (agradecimentos a [@lateralsummer](https://github.com/lateralsummer))
- [ ] Ferramentas MCP adicionais (as ferramentas atuais precisam ser refatoradas; novas ferramentas não são prioridade no momento)

## Licença

Licença MIT — consulte o arquivo [LICENSE](UnrealClaude/LICENSE).

## Créditos

- Desenvolvido para o Unreal Engine 5.8.
- Integra-se ao [Claude Code](https://claude.ai/code), da Anthropic.
