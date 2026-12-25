# Changelog

Mudanças do Martins Unreal Claude, da versão mais nova para a mais antiga.

O projeto segue o [versionamento semântico](https://semver.org/lang/pt-BR/): `MAIOR.MENOR.CORREÇÃO`. MAIOR quebra compatibilidade, MENOR traz recursos novos e CORREÇÃO só conserta problemas.

Para publicar uma versão:

1. Atualize `VersionName` e some 1 em `Version` no `UnrealClaude/UnrealClaude.uplugin`.
2. Registre as mudanças aqui.
3. Publique no GitHub uma release com a tag `vX.Y.Z`. É ela que o aviso de atualização do plugin consulta.

## [1.3.0] - 2026-12-25

### Adicionado

- **Idioma do painel:** português (padrão) ou inglês, em **Opções → Idioma do painel** ou nas configurações locais. A troca vale na hora e não depende do idioma do editor.

### Alterado

- Com o painel em inglês, os comandos com `/` aparecem em inglês. Os nomes nos dois idiomas continuam valendo.
- Os erros do Claude Code e o Quick Ask, que apareciam em inglês, agora seguem o idioma do painel.

## [1.2.0] - 2026-12-25

### Adicionado

- **Abas:** várias conversas abertas no mesmo painel, cada uma com seu rascunho e anexos.
- **Tokens e custo:** total da conversa na barra de status, salvo com ela.
- **Chat:** botão **↓ Novas mensagens** quando chega conteúdo e o chat está rolado para cima.
- **Ferramentas MCP:** Level Sequences (`sequencer`), grafos PCG (`pcg`) e pintura de camadas do terreno (`landscape`).
- **Ícone próprio** na aba, no menu e na barra de ferramentas.
- **Script de atualização** (`Tools/AtualizarPlugin.ps1`) para projetos que usam o plugin por cópia.
- **CI:** workflow do GitHub Actions que compila o plugin num runner próprio.

### Alterado

- **Nova conversa** e o **Histórico** abrem a conversa em outra aba, em vez de trocar a atual.
- O plugin PCG passou a ser uma dependência.

### Corrigido

- O chat deixava de acompanhar a resposta quando aparecia o cartão de uma ferramenta.

## [1.1.0] - 2026-12-25

### Adicionado

- **Ajuda:** botão na barra do painel que abre uma janela de perguntas e respostas, com busca, sobre todas as funções.
- **Conta:** login, troca de conta e status do Claude Code dentro do painel.
- **Chat:** novo visual, painel encaixado ao lado do Details, layout compacto e atalho `Ctrl+Shift+Y`.
- **Modelo e esforço:** seletores na caixa de mensagem, com padrão por projeto.
- **Caixa de mensagem:** imagens anexadas, arrastar e soltar, menções com `@` e comandos com `/`.
- **Contexto:** seleção do editor, log, Blueprint aberto e etiquetas que mostram o que será enviado.
- **Erros:** oferta de ajuda quando o Live Coding falha ou o teste do jogo termina com erros.
- **Respostas:** Regenerar, Editar, Copiar em cada bloco de código e ajuste do tamanho do texto.
- **Histórico:** conversas salvas, assuntos e exportação para Markdown.
- **Segurança:** aprovação de ações destrutivas, edições e comandos, prévia de diff, modo somente leitura e um único `Ctrl+Z` por resposta.
- **Ferramentas MCP:** Widget Blueprints (`widget`), Data Tables e Data Assets (`data`), Niagara (`niagara`) e Live Coding (`live_coding`).
- **Atualizações:** avisos de versão nova do Claude Code e do plugin.
- **Configurações:** caminho do Claude Code e porta do servidor MCP por usuário.
- **Tema:** cores claras ou escuras de acordo com o tema do editor.

### Corrigido

- Os botões A− e A+ apagavam do chat as respostas recebidas.
- Um bloco de código sem fechamento perdia a primeira linha.
- Código dentro de negrito e `***negrito itálico***` apareciam com marcas de Markdown.
- `execute_script` com C++ só terminava pelo tempo limite de 60 segundos.

## [1.0.0] - 2026-11-02

- Primeira versão para a Unreal Engine 5.8: chat no editor, servidor MCP e guias de instalação.
