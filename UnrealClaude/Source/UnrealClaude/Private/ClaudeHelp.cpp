// Copyright Silvanei Martins. Todos os direitos reservados.

#include "ClaudeHelp.h"
#include "ClaudeLanguage.h"
#include "ComposerCommands.h"

#define LOCTEXT_NAMESPACE "UnrealClaude"

namespace
{
	/** The command list comes from FComposerCommands, so it is always complete */
	FText MakeCommandsAnswer()
	{
		return FText::FromString(FComposerCommands::MakeHelpText()
			+ CLAUDE_TEXT("HelpCommandsKeys", "\n\nUse as setas para escolher, **Enter** para rodar e **Tab** para só completar. Acentos e maiúsculas não importam, e os nomes em inglês (`/model`, `/new`...) também valem."));
	}

	TArray<FClaudeHelpSection> MakeSections()
	{
		return {
			{ LOCTEXT("HelpSecStart", "Primeiros passos"), {
				{ LOCTEXT("HelpQOpen", "Como abro o painel?"),
				  LOCTEXT("HelpAOpen", "Use **Ctrl+Shift+Y**, o botão **Claude** na barra do editor ou **Tools → Martins Unreal Claude**.\n\nO atalho pode ser trocado em **Editor Preferences → Keyboard Shortcuts**.") },
				{ LOCTEXT("HelpQLogin", "Como entro na minha conta?"),
				  LOCTEXT("HelpALogin", "Clique em **Entrar**, no topo do painel, e escolha:\n\n- **Conta Claude (Pro/Max):** usa a sua assinatura.\n- **Anthropic Console (API):** cobra por uso.\n\nUm terminal e o navegador abrem para você concluir o login. O painel percebe sozinho quando ele termina.") },
				{ LOCTEXT("HelpQAccount", "O que tem no menu Conta?"),
				  LOCTEXT("HelpAAccount", "- **Trocar para conta Claude** e **Entrar com Anthropic Console:** mudam a conta usada.\n- **Claude Code (versão):** verifica se há atualização. Se houver, abre um terminal com `claude update`.\n- **Martins Unreal Claude (versão):** verifica se há uma versão nova do plugin e abre a página dela.\n- **Verificar status novamente:** consulta o login de novo.\n- **Sair:** encerra o login do Claude Code **em toda a máquina**, não só na Unreal.") },
				{ LOCTEXT("HelpQDot", "O que significa a bolinha colorida no topo?"),
				  LOCTEXT("HelpADot", "É o status do login:\n\n- **Verde:** conectado.\n- **Amarela:** verificando ou aguardando o login.\n- **Vermelha:** sem login ou Claude Code não encontrado.\n\nCom o painel estreito aparece só a bolinha. Passe o mouse sobre ela para ver o texto.") },
				{ LOCTEXT("HelpQAsk", "O que posso pedir?"),
				  LOCTEXT("HelpAAsk", "Dúvidas, código e ações no editor. Por exemplo:\n\n- \"Liste os atores do nível e diga quais estão sem colisão.\"\n- \"Crie um menu de pausa com os botões Continuar e Sair.\"\n- \"Leia o Output Log e explique o erro.\"\n- \"Crie um componente C++ de vida e compile.\"\n\nNuma conversa nova, os botões de sugestão só preenchem a caixa de mensagem. Nada é enviado até você clicar em **Enviar**.") },
			} },

			{ LOCTEXT("HelpSecCompose", "Escrever e enviar mensagens"), {
				{ LOCTEXT("HelpQKeys", "Quais teclas funcionam na caixa de mensagem?"),
				  LOCTEXT("HelpAKeys", "- **Enter:** envia.\n- **Shift+Enter:** quebra a linha.\n- **Seta para cima**, com a caixa vazia: traz as mensagens anteriores.\n- **Esc:** para a resposta em andamento.\n- **@:** menciona atores e assets.\n- **/:** abre os comandos.") },
				{ LOCTEXT("HelpQSend", "O que fazem os botões Enviar e Parar?"),
				  LOCTEXT("HelpASend", "**Enviar** manda a mensagem com os anexos. Enquanto o Claude responde, o botão vira **Parar**, que interrompe a resposta.\n\nParar não desfaz o que o Claude já alterou. Para isso, use **Ctrl+Z**.") },
				{ LOCTEXT("HelpQImage", "Como envio uma imagem?"),
				  LOCTEXT("HelpAImage", "Há quatro jeitos:\n\n- **+ Imagem:** escolhe arquivos PNG, JPG ou BMP.\n- **Colar:** cola um print (ou texto) da área de transferência.\n- **Arrastar** a imagem do Explorer para a caixa.\n- `/capturar`: anexa uma captura do viewport.\n\nO limite é de 5 imagens por mensagem. O **X** da miniatura remove a imagem.") },
				{ LOCTEXT("HelpQDrag", "O que acontece quando arrasto algo para a caixa?"),
				  LOCTEXT("HelpADrag", "- **Imagem:** é anexada.\n- **Outro arquivo** (`.cpp`, `.h`, log): entra o caminho dele, para o Claude ler.\n- **Asset ou pasta** do Content Browser: entra o caminho `/Game/...`.\n- **Ator** do Outliner: entra o nome e a classe dele.") },
				{ LOCTEXT("HelpQMention", "Para que serve o @?"),
				  LOCTEXT("HelpAMention", "Digite `@` e parte de um nome para citar algo sem copiar o caminho. A lista mostra:\n\n- **Aberto:** assets abertos no editor.\n- **Ator:** atores do nível, pelo nome ou pela classe.\n- **Asset:** assets do projeto, a partir de 2 letras.\n\n**Enter** ou **Tab** insere, **Esc** fecha.") },
				{ LOCTEXT("HelpQCommands", "Quais são os comandos com /?"), MakeCommandsAnswer() },
				{ LOCTEXT("HelpQModel", "Qual modelo devo escolher?"),
				  LOCTEXT("HelpAModel", "O seletor **Modelo** fica na caixa de mensagem e vale para as próximas mensagens:\n\n- **Opus:** o mais indicado para tarefas complexas e refatorações.\n- **Sonnet:** equilíbrio entre qualidade e velocidade.\n- **Haiku:** rápido e econômico, para perguntas simples.\n- **Fable:** o modelo Fable mais recente.\n- **Padrão:** usa o modelo definido no projeto ou, sem ele, o do Claude Code.") },
				{ LOCTEXT("HelpQEffort", "O que é o Esforço?"),
				  LOCTEXT("HelpAEffort", "É quanto o Claude raciocina antes de responder, de **Baixo** a **Máximo**. Mais esforço ajuda em problemas difíceis, mas demora e consome mais.") },
				{ LOCTEXT("HelpQQuickAsk", "O que é o Quick Ask Claude?"),
				  LOCTEXT("HelpAQuickAsk", "É uma pergunta rápida sem abrir o painel, em **Tools → Quick Ask Claude**. A resposta aparece numa notificação e é cortada em 300 caracteres. Para respostas longas, use o chat.") },
			} },

			{ LOCTEXT("HelpSecContext", "Contexto: o que o Claude recebe"), {
				{ LOCTEXT("HelpQChips", "O que são as etiquetas acima do texto?"),
				  LOCTEXT("HelpAChips", "Mostram o que vai junto com a mensagem. Passe o mouse para ver o conteúdo e use o **×** para retirar.\n\n- **Unreal Engine:** boas práticas da engine e ferramentas do editor.\n- **Projeto:** resumo do projeto e do nível.\n- **Seleção, Log, Blueprint e erros:** vão só na próxima mensagem.\n\nAs duas primeiras vão em todas as mensagens. Desligadas, viram **+ Unreal Engine** e **+ Projeto**; clique para religar.") },
				{ LOCTEXT("HelpQSelection", "O que faz o botão Usar seleção?"),
				  LOCTEXT("HelpASelection", "Anexa os atores selecionados no nível (classe, posição e componentes) e os assets selecionados no Content Browser. Depois você pode escrever, por exemplo, \"alinhe estes atores no eixo X\".") },
				{ LOCTEXT("HelpQLog", "O que faz o botão Anexar log?"),
				  LOCTEXT("HelpALog", "Anexa os erros e warnings recentes do Output Log. Mensagens repetidas são agrupadas.") },
				{ LOCTEXT("HelpQBlueprint", "O que é o botão + Incluir BP_...?"),
				  LOCTEXT("HelpABlueprint", "Aparece quando há um Blueprint aberto. Ele anexa um resumo do último Blueprint usado: classe pai, componentes, variáveis, funções e eventos. O comando `/blueprint` faz o mesmo.") },
				{ LOCTEXT("HelpQRefresh", "Quando uso Atualizar contexto do projeto?"),
				  LOCTEXT("HelpARefresh", "Depois de criar classes, trocar de nível ou mudar muitos atores. Em **Opções → Atualizar contexto do projeto**, o plugin coleta de novo os arquivos, as classes e os atores.") },
				{ LOCTEXT("HelpQErrors", "Por que apareceu \"Pedir ajuda ao Claude\"?"),
				  LOCTEXT("HelpAErrors", "Porque o Live Coding falhou ou o teste do jogo (Play) terminou com erros. O botão abre o chat com os erros anexados e uma pergunta sugerida. Você revisa antes de enviar.\n\nPara desligar o aviso, use **Project Settings → Plugins → Unreal Claude → Errors**.") },
			} },

			{ LOCTEXT("HelpSecReplies", "Respostas do Claude"), {
				{ LOCTEXT("HelpQCopy", "Como copio uma resposta ou um código?"),
				  LOCTEXT("HelpACopy", "O **Copiar** da mensagem copia a resposta inteira. O **Copiar** no topo de cada bloco copia só o código.\n\nPara selecionar apenas um trecho, ligue **Opções → Texto simples**.") },
				{ LOCTEXT("HelpQRegenerate", "O que faz o Regenerar?"),
				  LOCTEXT("HelpARegenerate", "Pede outra resposta para a mesma mensagem, com os mesmos anexos. A resposta antiga sai da conversa, mas o que ela alterou no editor **não** é desfeito.") },
				{ LOCTEXT("HelpQEdit", "O que faz o Editar?"),
				  LOCTEXT("HelpAEdit", "Retira a sua última mensagem e a resposta do chat e devolve o texto e os anexos para a caixa, para você corrigir e enviar de novo. As alterações já feitas no editor **não** são desfeitas.") },
				{ LOCTEXT("HelpQTools", "O que são as ferramentas listadas durante a resposta?"),
				  LOCTEXT("HelpATools", "São as ações do Claude no projeto, como ler um arquivo ou mover um ator. Clique para expandir e ver o resultado de cada uma.") },
				{ LOCTEXT("HelpQNewMessages", "O que é o botão ↓ Novas mensagens?"),
				  LOCTEXT("HelpANewMessages", "Aparece quando chega conteúdo novo e você rolou o chat para cima. Clique nele para ir ao fim e voltar a acompanhar a resposta.") },
				{ LOCTEXT("HelpQUsage", "O que são os tokens e o valor no rodapé?"),
				  LOCTEXT("HelpAUsage", "É o total consumido pela conversa aberta, incluindo respostas regeneradas. Passe o mouse para ver a divisão entre entrada, cache e saída.\n\nO valor em dólares é o preço da API. Com assinatura Pro ou Max ele **não** é cobrado: serve só de referência. Conversas anteriores à versão 1.2.0 começam a contar a partir da próxima mensagem.") },
				{ LOCTEXT("HelpQFont", "Como mudo o tamanho do texto e as cores?"),
				  LOCTEXT("HelpAFont", "**A−** e **A+** mudam o texto das respostas do Claude. Os botões ficam desligados enquanto ele responde.\n\nAs cores seguem o tema do editor, em **Editor Preferences → Appearance → Theme**.") },
			} },

			{ LOCTEXT("HelpSecHistory", "Conversas e histórico"), {
				{ LOCTEXT("HelpQNew", "Nova conversa ou Limpar chat apagam o que eu tinha?"),
				  LOCTEXT("HelpANew", "Não. **Nova conversa** abre outra aba, e **Limpar chat** começa uma conversa vazia na mesma aba. A anterior continua no **Histórico**. O Claude só deixa de lembrar dela na conversa nova.\n\nVale começar uma nova ao mudar de assunto.") },
				{ LOCTEXT("HelpQTabs", "Como funcionam as abas?"),
				  LOCTEXT("HelpATabs", "Elas aparecem quando há mais de uma conversa aberta. Clique para trocar; o texto e os anexos ainda não enviados ficam guardados em cada aba.\n\nO **×** fecha a aba, mas a conversa continua no **Histórico**. O Claude responde uma conversa por vez: espere a resposta terminar, ou pare com **Esc**, para trocar. As abas não são reabertas quando você fecha o painel ou o editor.") },
				{ LOCTEXT("HelpQHistory", "Como volto a uma conversa antiga?"),
				  LOCTEXT("HelpAHistory", "Abra **Histórico** e clique na conversa. Ela abre numa aba, e as próximas mensagens continuam dela.\n\n**Opções → Restaurar última conversa** abre direto a mais recente.") },
				{ LOCTEXT("HelpQTopics", "Como organizo as conversas por assunto?"),
				  LOCTEXT("HelpATopics", "- **Histórico → + Novo assunto...** cria o assunto e move a conversa atual para ele.\n- **Assunto desta conversa** troca o assunto.\n- **Excluir assunto** devolve as conversas para **Geral**, sem apagar nenhuma.") },
				{ LOCTEXT("HelpQDelete", "Como excluo uma conversa?"),
				  LOCTEXT("HelpADelete", "Clique no **×** ao lado dela em **Histórico** e confirme. O arquivo é apagado do disco e não dá para recuperar pelo plugin.") },
				{ LOCTEXT("HelpQExport", "Como salvo uma conversa em arquivo?"),
				  LOCTEXT("HelpAExport", "Use **Opções → Exportar para Markdown** ou `/exportar`. O arquivo vai para `Saved/UnrealClaude/Exports`. Para exportar uma conversa antiga, abra-a antes pelo **Histórico**.") },
				{ LOCTEXT("HelpQWhere", "Onde ficam as conversas salvas?"),
				  LOCTEXT("HelpAWhere", "Em `Saved/UnrealClaude/Conversations`, dentro do projeto, com um arquivo por conversa. **Histórico → Abrir pasta das conversas** abre o local.") },
			} },

			{ LOCTEXT("HelpSecSafety", "Segurança e desfazer"), {
				{ LOCTEXT("HelpQUndo", "Como desfaço o que o Claude fez?"),
				  LOCTEXT("HelpAUndo", "Depois que a resposta terminar, um **Ctrl+Z** no editor desfaz tudo o que ela alterou no nível e nos assets abertos.\n\n**Não** são desfeitos com Ctrl+Z:\n\n- arquivos de código e comandos de terminal;\n- excluir, renomear, mover ou reimportar assets;\n- alterações feitas antes de abrir outro nível.\n\nPor isso, use controle de versão, como o Git, e faça commit antes de pedidos grandes.") },
				{ LOCTEXT("HelpQApproval", "Quando o Claude pede a minha aprovação?"),
				  LOCTEXT("HelpAApproval", "Antes de:\n\n- excluir atores;\n- excluir, renomear, mover, reimportar ou alterar propriedades de assets;\n- alterar Material Instances ou materiais de Skeletal Mesh;\n- criar ou editar arquivos do projeto;\n- rodar comandos de terminal, scripts ou comandos de console.\n\nCriar e mover atores ou editar Blueprints **não** pede aprovação, mas pode ser desfeito com Ctrl+Z.") },
				{ LOCTEXT("HelpQAllow", "Qual a diferença entre os botões de aprovação?"),
				  LOCTEXT("HelpAAllow", "- **Permitir** ou **Aplicar:** só desta vez.\n- **Sempre nesta sessão:** não pergunta mais sobre esse tipo de ação até você fechar o editor. Para arquivos, vale para **todas** as edições; para o terminal, para **todos** os comandos.\n- **Negar** ou **Descartar:** não executa e avisa o Claude. Fechar a janela no X faz o mesmo.") },
				{ LOCTEXT("HelpQDiff", "O que são as linhas verdes e vermelhas na aprovação?"),
				  LOCTEXT("HelpADiff", "É a prévia da edição do arquivo: em verde, as linhas que entram; em vermelho, as que saem. O topo mostra o arquivo e o total de linhas.") },
				{ LOCTEXT("HelpQReadOnly", "O que é o modo Somente leitura?"),
				  LOCTEXT("HelpAReadOnly", "O Claude consulta o projeto, mas não altera arquivos nem o nível e não roda comandos. Bom para tirar dúvidas sem risco.\n\nLigue em **Opções → Somente leitura** ou com `/somenteleitura`. Uma etiqueta laranja mostra que está ligado, e o **×** dela desliga.") },
			} },

			{ LOCTEXT("HelpSecEditor", "O que o Claude faz no editor"), {
				{ LOCTEXT("HelpQActors", "Ele mexe em atores e níveis?"),
				  LOCTEXT("HelpAActors", "Sim. Ele lista, cria, move e exclui atores, altera propriedades, abre e cria níveis e captura o viewport para analisar a cena.") },
				{ LOCTEXT("HelpQBPTools", "Ele edita Blueprints?"),
				  LOCTEXT("HelpABPTools", "Sim. Ele consulta e cria Blueprints, variáveis, funções, nós e ligações, e edita máquinas de estado de Animation Blueprints. Em grafos grandes, peça uma mudança por vez e confira o resultado.") },
				{ LOCTEXT("HelpQUMG", "Ele cria telas (UMG)?"),
				  LOCTEXT("HelpAUMG", "Sim. Ele cria Widget Blueprints com textos, botões, imagens, barras e painéis, e ajusta posição, cor e fonte. Por exemplo: \"crie um HUD com barra de vida no canto superior esquerdo\".") },
				{ LOCTEXT("HelpQData", "Ele trabalha com Data Tables e Data Assets?"),
				  LOCTEXT("HelpAData", "Sim. Ele cria tabelas, lê, altera, renomeia e remove linhas, e cria ou edita Data Assets. Por exemplo: \"dobre o dano de todas as armas da DT_Armas\".") },
				{ LOCTEXT("HelpQNiagara", "Ele cria efeitos Niagara?"),
				  LOCTEXT("HelpANiagara", "Ele cria sistemas a partir de templates, ajusta os parâmetros expostos (`User.*`) e os coloca no nível. Editar emissores e módulos ainda é feito por você, no editor do Niagara.") },
				{ LOCTEXT("HelpQSequencer", "Ele cria cinemáticas no Sequencer?"),
				  LOCTEXT("HelpASequencer", "Sim, o básico: cria Level Sequences, anima posição, rotação, escala, visibilidade e lente da câmera, e faz cortes entre câmeras. Por exemplo: \"crie uma sequência de 5 segundos com a câmera se aproximando da porta\".\n\nÁudio, animações de personagem, eventos e a renderização do vídeo ficam com você.") },
				{ LOCTEXT("HelpQPCG", "Ele trabalha com PCG?"),
				  LOCTEXT("HelpAPCG", "Sim. Ele lê e cria grafos PCG, adiciona, configura e liga nós, coloca volumes no nível e gera o resultado. Por exemplo: \"crie um PCG que espalhe árvores nesta área\".") },
				{ LOCTEXT("HelpQLandscape", "Ele pinta o Landscape?"),
				  LOCTEXT("HelpALandscape", "Ele pinta e apaga as camadas do material, num círculo ou no terreno inteiro. O material precisa ter camadas. Uma camada nunca usada precisa de um asset **Layer Info**, que ele pode criar se você pedir.\n\nEsculpir a altura do terreno ainda não é possível.") },
				{ LOCTEXT("HelpQOtherTools", "E materiais, personagens, controles e assets?"),
				  LOCTEXT("HelpAOtherTools", "- **Materiais:** cria e ajusta instâncias e aplica materiais.\n- **Personagens:** consulta e ajusta movimento e dados do personagem.\n- **Enhanced Input:** cria ações e contextos de mapeamento.\n- **Assets:** busca, organiza e mostra dependências e quem usa cada asset.") },
				{ LOCTEXT("HelpQLiveCoding", "Ele compila o C++?"),
				  LOCTEXT("HelpALiveCoding", "Sim, no Windows, pelo Live Coding e com o editor aberto. Se der erro, ele lê a mensagem e tenta corrigir.\n\nMudanças em `UPROPERTY`, `UFUNCTION`, `UCLASS`, construtores ou na estrutura das classes exigem fechar o editor e compilar pela IDE.") },
				{ LOCTEXT("HelpQSave", "O que ele altera já fica salvo?"),
				  LOCTEXT("HelpASave", "Nem sempre. Mudanças no nível, em Blueprints, telas e tabelas costumam ficar pendentes: confira e use **File → Save All**. Já os arquivos de código e algumas operações em assets são gravados na hora.") },
			} },

			{ LOCTEXT("HelpSecSettings", "Configurações"), {
				{ LOCTEXT("HelpQSettings", "Onde ficam as configurações do projeto?"),
				  LOCTEXT("HelpASettings", "Em **Project Settings → Plugins → Unreal Claude**. Elas valem para toda a equipe:\n\n- **Default model** e **Default effort:** usados quando o chat está em **Padrão**.\n- **Check for updates:** avisos de versão nova do Claude Code e do plugin.\n- **Offer help:** avisos de erro do Live Coding e do Play.\n- **Auto-approve:** pulam os pedidos de aprovação. Deixe desligadas, a menos que confie totalmente no que será executado.") },
				{ LOCTEXT("HelpQLanguage", "Como mudo o idioma do painel?"),
				  LOCTEXT("HelpALanguage", "Em **Opções → Idioma do painel**, ou em **Project Settings → Plugins → Unreal Claude (Local)**. A troca vale na hora e só para você.\n\nMudam os textos do plugin: painel, menus, aprovações, ajuda e comandos. As mensagens que já estão no chat ficam como estavam. O idioma do editor não muda, e o Claude responde no idioma em que você escreve.") },
				{ LOCTEXT("HelpQLocal", "Onde mudo o caminho do Claude Code e a porta?"),
				  LOCTEXT("HelpALocal", "Em **Project Settings → Plugins → Unreal Claude (Local)**. Essas opções valem só para você. A porta nova (o padrão é 3000) só vale depois de reiniciar o editor.") },
			} },

			{ LOCTEXT("HelpSecProblems", "Problemas comuns"), {
				{ LOCTEXT("HelpQNoCli", "Aparece \"CLI não encontrada\". E agora?"),
				  LOCTEXT("HelpANoCli", "O Claude Code não está instalado ou não foi localizado:\n\n1. Num terminal, rode `npm install -g @anthropic-ai/claude-code`.\n2. Confira com `claude --version`.\n3. Reinicie o editor.\n\nSe ele está instalado em outro lugar, informe o caminho em **Unreal Claude (Local)**.") },
				{ LOCTEXT("HelpQSlow", "O Claude está demorando ou parece travado."),
				  LOCTEXT("HelpASlow", "Tarefas grandes e esforço alto demoram mais. Se o painel avisar que não há resposta há um bom tempo, pare com **Esc** e tente de novo.\n\nAntes disso, veja se não há uma janela de aprovação esperando por você. Para respostas mais rápidas, use Sonnet ou Haiku e um esforço menor.") },
				{ LOCTEXT("HelpQNoTools", "O Claude diz que não tem acesso às ferramentas do editor."),
				  LOCTEXT("HelpANoTools", "1. Veja se o modo **Somente leitura** está ligado.\n2. Na pasta do plugin, em `Resources/mcp-bridge`, rode `npm install`.\n3. Veja se outro programa usa a porta 3000. Se usar, troque a porta em **Unreal Claude (Local)**.\n4. Reinicie o editor.") },
				{ LOCTEXT("HelpQReport", "Como relato um problema?"),
				  LOCTEXT("HelpAReport", "Anote o que você pediu, o que esperava e o que aconteceu, junto com a versão do plugin (menu **Conta**). O log do editor fica em `Saved/Logs`; procure por `LogUnrealClaude`.\n\nRegistre em [github.com/SilvaneiMartins/MartinsUrealClaude/issues](https://github.com/SilvaneiMartins/MartinsUrealClaude/issues). Revise o log antes de publicar, pois ele pode conter dados do seu projeto.") },
			} },
		};
	}
}

const TArray<FClaudeHelpSection>& FClaudeHelp::GetSections()
{
	// One list per language: the commands answer is built once, and the help window keeps pointers to the entries
	static TArray<FClaudeHelpSection> Portuguese, English;
	TArray<FClaudeHelpSection>& Sections = FClaudeLanguage::IsEnglish() ? English : Portuguese;
	if (Sections.Num() == 0)
	{
		Sections = MakeSections();
	}
	return Sections;
}

bool FClaudeHelp::Matches(const FClaudeHelpSection& Section, const FClaudeHelpEntry& Entry, const FString& Search)
{
	TArray<FString> Words;
	FComposerCommands::Fold(Search).ParseIntoArrayWS(Words);
	if (Words.Num() == 0)
	{
		return true;
	}

	const FString Text = FComposerCommands::Fold(Section.Title.ToString() + TEXT("\n") + Entry.Question.ToString() + TEXT("\n") + Entry.Answer.ToString());
	for (const FString& Word : Words)
	{
		if (!Text.Contains(Word))
		{
			return false;
		}
	}
	return true;
}

#undef LOCTEXT_NAMESPACE
