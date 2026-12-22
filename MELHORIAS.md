# Melhorias — Martins Unreal Claude

Lista de features que podem deixar o plugin mais útil, organizada por área e com uma estimativa de prioridade e esforço.

- **Prioridade:** 🔴 alta · 🟡 média · 🟢 baixa
- **Esforço:** P (horas) · M (1–2 dias) · G (vários dias)

Marque com `[x]` quando implementar.

---

## 1. Chat e caixa de mensagem

- [ ] 🔴 **P — Atalho Ctrl+Shift+C de verdade.** O tooltip anuncia o atalho, mas nenhum chord está registrado em `FUnrealClaudeCommands`. Registrar com `FInputChord(EKeys::C, EModifierKey::Control | EModifierKey::Shift)` e mapear na `LevelEditorModule.GetGlobalLevelEditorActions()`.
- [ ] 🔴 **M — Arrastar e soltar imagens** na caixa de mensagem (`OnDrop` com `FExternalDragOperation`), além do botão "+ Imagem" e do "Colar".
- [ ] 🔴 **M — Arrastar assets/atores para o chat.** Soltar um asset do Content Browser ou um ator do Outliner insere uma referência (`/Game/...` ou nome do ator) no texto, como contexto para o Claude.
- [ ] 🟡 **M — Menções com `@`.** Digitar `@` abre uma lista com atores do nível, assets recentes e Blueprints abertos.
- [ ] 🟡 **M — Comandos com `/`.** Exemplos: `/limpar`, `/nova`, `/modelo sonnet`, `/capturar` (viewport), `/log` (últimos erros do Output Log).
- [ ] 🟡 **P — Botões por mensagem:** "Regenerar resposta" na última resposta do Claude e "Editar e reenviar" na última mensagem do usuário.
- [ ] 🟡 **P — Botão "Copiar" em cada bloco de código** (hoje só existe para a mensagem inteira).
- [ ] 🟢 **P — Rolagem inteligente.** Mostrar um botão "↓ Novas mensagens" quando o usuário rolou para cima durante o streaming.
- [ ] 🟢 **P — Contador de tokens/custo.** O evento `Result` do stream já traz duração e uso; mostrar o total da conversa na barra de status.

## 2. Conversas e histórico

- [ ] 🔴 **M — Lista de conversas anteriores.** Salvar cada sessão em `Saved/UnrealClaude/Conversations/*.json` e mostrar um menu "Histórico" com título, data e modelo usado. Hoje só existe "Restaurar sessão anterior".
- [ ] 🟡 **P — Exportar conversa para Markdown** (`Saved/UnrealClaude/Exports/`), útil para documentar decisões do projeto.
- [ ] 🟡 **P — Título automático da conversa** a partir da primeira mensagem.
- [ ] 🟢 **G — Várias conversas em abas** dentro do mesmo painel.

## 3. Contexto do editor (o que o Claude "enxerga")

- [ ] 🔴 **M — Botão "Usar seleção".** Envia os atores selecionados no nível (nome, classe, transform, componentes) ou os assets selecionados no Content Browser como contexto da próxima mensagem.
- [ ] 🔴 **M — Erros de compilação como contexto.** Após um build com falha (Live Coding ou Hot Reload), oferecer "Pedir ajuda ao Claude" já com o log de erro anexado.
- [ ] 🟡 **M — Blueprint aberto como contexto.** Quando um Blueprint está aberto no editor, oferecer um chip "Incluir BP_Xyz" acima da caixa de mensagem.
- [ ] 🟡 **P — Indicador de contexto ativo:** chips mostrando o que vai junto na próxima mensagem (Engine, Projeto, Seleção, Imagens), cada um removível.

## 4. Segurança e controle das ferramentas (MCP)

- [ ] 🔴 **M — Aprovação para ações destrutivas.** Hoje só a execução de scripts pede aprovação (`bAutoApproveScripts`). Estender o mesmo diálogo para `delete_actors`, `run_console_command` e alterações em assets, com "Permitir / Permitir sempre nesta sessão / Negar".
- [ ] 🔴 **M — Desfazer agrupado.** Envolver cada resposta do Claude em uma `FScopedTransaction`, para que um único Ctrl+Z desfaça tudo o que ele alterou no nível.
- [ ] 🟡 **P — Modo "somente leitura".** Um toggle em Opções que expõe apenas as ferramentas de consulta (listar atores, consultar Blueprint, buscar assets, ler log).
- [ ] 🟡 **M — Prévia de diff** para arquivos C++ que o Claude editar, com "Aplicar / Descartar".

## 5. Novas ferramentas MCP

- [ ] 🟡 **G — UMG / Widget Blueprints:** criar widgets e montar a hierarquia (Canvas, Text, Button).
- [ ] 🟡 **M — Data Tables e Data Assets:** criar, ler e editar linhas.
- [ ] 🟡 **G — Niagara:** criar sistemas a partir de templates e ajustar parâmetros expostos.
- [ ] 🟢 **G — Sequencer:** criar Level Sequences e adicionar trilhas/keyframes básicos.
- [ ] 🟢 **G — PCG / Landscape:** consultar e ajustar grafos PCG; pintar camadas do landscape.
- [ ] 🟡 **P — Live Coding pela ferramenta.** O módulo `LiveCoding` já é dependência; expor "compilar agora" para o Claude rodar após editar C++ e ler o resultado.

## 6. Experiência de instalação e conta

- [ ] 🔴 **P — Detectar versão do Claude Code CLI** e avisar quando estiver desatualizada (`claude --version`).
- [ ] 🟡 **M — Verificação de atualização do plugin**, comparando a versão do `.uplugin` com a última release no GitHub.
- [ ] 🟡 **P — Ampliar a página de configurações.** `UUnrealClaudeSettings` (Project Settings → Plugins) hoje só tem a aprovação automática de scripts; adicionar o modelo/esforço padrão do projeto, a porta do MCP e o caminho do CLI.
- [ ] 🟢 **P — Script de atualização** para projetos que usam o plugin por cópia (como o CityMartins): copia `Source/` e apaga `Binaries/` e `Intermediate/` automaticamente.

## 7. Interface

- [ ] 🟡 **M — Tema claro/escuro** seguindo o tema do editor (hoje as cores do chat são fixas para o tema escuro).
- [ ] 🟡 **P — Tamanho da fonte do chat** ajustável (Ctrl + roda do mouse ou opção no menu).
- [ ] 🟢 **M — Localização (pt-BR / en).** Os textos já usam `LOCTEXT`; extrair com o Localization Dashboard e manter o inglês como idioma base.
- [ ] 🟢 **P — Ícone próprio** do plugin na aba e na barra de ferramentas, em vez do ícone genérico.

## 8. Qualidade e manutenção

- [ ] 🔴 **M — Testes de automação** (`IMPLEMENT_SIMPLE_AUTOMATION_TEST`) para o parser NDJSON, a montagem da linha de comando (`--model`, `--effort`) e a validação de parâmetros das ferramentas MCP.
- [ ] 🟡 **P — CI no GitHub Actions** compilando o plugin com `RunUAT BuildPlugin` a cada push (exige um runner self-hosted com a Unreal instalada).
- [ ] 🟡 **P — CHANGELOG.md** e versionamento semântico no `.uplugin` (hoje está fixo em 1.0.0, o que dificulta saber qual versão está instalada).
