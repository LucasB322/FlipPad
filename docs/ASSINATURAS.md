# Planos pagos (assinaturas): o que existe e o que falta

Revisão feita em 30/12/2026 no repositório inteiro (código, telas, textos, workflows e documentos).

**A palavra tem dois sentidos neste projeto.** Este documento trata da assinatura *comercial*: planos pagos pelo usuário.
Quando `DISTRIBUICAO.md` e `v4/NOTAS-DE-LANCAMENTO.md` listam "assinaturas" entre as pendências, falam da assinatura
*digital* dos pacotes (certificados do Windows, da Apple e a chave do Android). As duas estão pendentes, por motivos
diferentes.

## Situação: não há nada pronto

Não existe implementação parcial para completar. A procura no repositório não encontrou:

- nenhum plano, benefício, preço, período ou teste grátis definido;
- nenhuma tela de planos, compra, gerenciamento ou restauração;
- nenhuma ligação com Google Play, App Store, Microsoft Store ou outro meio de pagamento (o manifesto do Android não pede
  a permissão de compras);
- nenhuma conta de usuário e nenhum servidor: o FlipPad não usa a rede;
- nenhum recurso limitado: tudo o que o aplicativo faz está liberado para todos.

| Item pedido | Hoje | O que falta |
|---|---|---|
| Estrutura dos planos | Não existe | Decisões da seção 1 |
| Telas de assinatura | Não existem | Seção 4; dependem da seção 1 |
| Contratação | Não existe | Código por loja (seção 3) e produtos cadastrados em cada loja |
| Gerenciamento | Não existe | Tela com o estado atual e o atalho para a página de assinaturas da loja |
| Restauração de compras | Não existe | Botão "Restaurar compras" e a consulta à loja em cada plataforma |
| Validação | Não existe | Servidor (seção 6) |
| Integração com as lojas | Não existe | Contas de desenvolvedor, contratos e os bloqueios da seção 3 |
| Erros de pagamento | Não existe | Seção 5 |
| Estado da assinatura ↔ recursos | Não existe | Saber quais recursos cada plano libera (seção 1) e a ligação da seção 2 |

Nenhuma tela foi criada nesta atualização: sem planos definidos, ela mostraria condições inventadas.

## 1. Decisões do dono do produto (vêm antes do código)

1. Haverá versão gratuita? O que ela inclui e o que fica só no plano pago?
2. Quantos planos, com que nomes, por qual período (mensal, anual, outro) e por qual preço em cada país?
3. Haverá teste grátis ou preço de entrada? De quanto tempo e para quem?
4. A assinatura vale em todos os aparelhos da pessoa ou só na loja em que foi comprada? Valer em todos exige **conta de
   usuário e servidor**, que o FlipPad não tem.
5. O que acontece quando a assinatura termina? Em especial: os projetos continuam abrindo, podendo ser editados e
   exportados? E os desenhos feitos com um recurso pago?
6. Quanto tempo o plano continua valendo sem internet?
7. Quem vende: pessoa física ou empresa, em nome de quem, com qual política de reembolso e qual canal de atendimento?
8. Quem escreve os termos de uso e a política de privacidade (com LGPD, se houver conta e servidor)?
9. No Windows e no Linux: vender pela loja da Microsoft, por um site próprio ou não vender?

## 2. Onde isso entra na arquitetura atual

O motor, os projetos e as telas não precisam mudar. A proposta é um módulo novo e isolado, que hoje **não existe**:

- `src/licensing`: guarda o estado da assinatura e responde "este recurso está liberado?". Uma interface única de loja, com
  uma implementação por plataforma e uma falsa para testes.
- Um controlador para o QML, como os que já existem (`BrushController`, `ExportController`), que mostra os planos, compra,
  restaura e abre o gerenciamento.
- Cada recurso pago pergunta ao controlador antes de começar. Quais recursos são esses depende da seção 1.

Cuidados que valem para qualquer decisão: a abertura do aplicativo não espera a loja nem a internet, e uma falha na loja
nunca impede abrir ou salvar um projeto.

## 3. Por plataforma

**Bloqueio comum.** O Qt 6 não tem módulo de compras: o Qt Purchasing saiu na versão 6.0 e virou só um exemplo [1]. A
ligação com cada loja precisa ser escrita na linguagem da plataforma.

### Android (Google Play)

- Recursos digitais vendidos num aplicativo da Play usam o faturamento do Google Play, salvo programas específicos [2].
- A biblioteca Play Billing precisa ser a versão 8 ou mais nova para aplicativos novos e atualizações [3].
- **O pacote atual não seria aceito na Play, com ou sem assinatura.** Desde 31/08/2026, aplicativos novos e atualizações
  precisam mirar o Android 16 (API 36) [4]; os workflows geram o APK com a API 33, a que o Qt 6.5.3 aceita.
- Bibliotecas com páginas de 16 KB também são exigidas de quem mira o Android 15 ou mais novo [5]. Na linha 6.5 do Qt, isso
  só foi anunciado a partir da 6.5.11, para clientes comerciais [6]. **Publicar na Play pede uma versão mais nova do Qt**,
  com nova rodada de testes. Instalar o APK direto continua funcionando.
- O nome do pacote ainda é o de exemplo (`org.qtproject.example.flippad_papercraft`). Precisa ser trocado antes da primeira
  publicação, porque depois não muda.
- Faltam: conta no Play Console com perfil de pagamentos, chave de assinatura fixa, produtos cadastrados e faixa de teste.

### iOS (App Store)

- O workflow só compila para o simulador; falta a conta Apple Developer, com os contratos de aplicativos pagos e os dados
  bancários e fiscais.
- O StoreKit 2 só é oferecido em Swift: a ligação com o C++ precisa de uma ponte.
- Um meio de restaurar compras é exigência da revisão da Apple [7]; os termos de uso e a política de privacidade também
  precisam estar acessíveis.
- O Qt vai ligado estaticamente no iOS: ver a exigência da LGPL em `LICENCAS.md`.

### Windows

- As compras da Microsoft Store usam a API `Windows.Services.Store` [8], que pede um pacote com identidade (MSIX). O
  FlipPad é entregue como `.exe` portátil e `.zip`.
- Fora da loja: meio de pagamento, servidor de licenças e certificado de assinatura digital próprios.

### Linux

- Não há loja com assinaturas integrada: só venda própria, com servidor de licenças.

## 4. Estados que a interface precisa mostrar

| Estado | Recursos do plano | O que a pessoa precisa ver |
|---|---|---|
| Sem assinatura | Não | Os planos (se existirem) |
| Pagamento pendente | Não | Que a compra foi pedida e espera confirmação |
| Ativa | Sim | Plano, data da renovação e como cancelar |
| Cancelada, ainda no período pago | Sim | Até quando vale e como voltar atrás |
| Em carência (a renovação falhou) | Sim | Que o pagamento falhou, com o atalho para corrigir |
| Suspensa por falta de pagamento | Não | O mesmo aviso, sem apagar nada |
| Pausada (Google Play) | Não | Quando volta |
| Expirada | Não | Como assinar de novo |
| Reembolsada ou revogada | Não | Que o acesso terminou |
| Não foi possível verificar | Conforme a decisão 6 | Que não houve conexão, sem acusar a pessoa |

A Google Play distingue pendente, ativa, pausada, em carência, suspensa, cancelada e expirada [9]; na carência o acesso
continua, na suspensão não [10].

## 5. Erros a tratar

| Situação | Resposta |
|---|---|
| A pessoa desistiu | Voltar à tela, sem mensagem de erro |
| Pagamento recusado | Dizer que a loja recusou e que nada foi liberado |
| Pagamento em análise | Liberar só depois da confirmação, mesmo com o aplicativo fechado |
| Já existe uma assinatura | Oferecer a restauração, nunca cobrar de novo |
| Compra feita em outra conta da loja | Explicar qual conta está em uso |
| Loja indisponível, desatualizada ou ausente | Manter o aplicativo funcionando e avisar só na tela de planos |
| Queda no meio da compra | Conferir com a loja na volta e concluir o que ficou pendente |
| Validação falhou | Tentar de novo; não cancelar o acesso por uma falha do servidor |
| Relógio do aparelho alterado | Usar a data do servidor |

## 6. Validação

- O servidor confere cada compra com a loja: na Google Play, `purchases.subscriptionsv2.get` mais as notificações em
  tempo real [9]; na Apple, a App Store Server API e as notificações do servidor. O aparelho sozinho não é prova.
- Compras novas na Play precisam ser confirmadas pelo aplicativo ou pelo servidor; as renovações, não [10].
- O aparelho guarda uma cópia do último estado conferido, com validade, para funcionar sem internet.
- Registro mínimo de dados pessoais, com prazo de guarda e exclusão a pedido.

## 7. Testes antes de lançar

- Loja falsa nos testes automáticos: todos os estados da seção 4 e todos os erros da seção 5.
- Ambientes de teste das lojas: compra, renovação acelerada, cancelamento, carência, reembolso, troca de plano, troca de
  aparelho e restauração.
- Aparelhos de verdade, com contas de teste, em cada loja.
- Sem internet, com internet ruim e com o aplicativo fechado no meio da compra.
- Que nenhum projeto deixa de abrir por causa da assinatura.

## 8. Ordem sugerida

1. Responder a seção 1.
2. Trocar o nome do pacote, criar as contas das lojas e as chaves de assinatura digital.
3. Atualizar o Qt para uma versão aceita pela Play e repetir os testes de Windows e Android.
4. Módulo `src/licensing` com a loja falsa, as telas e os testes.
5. Servidor de validação.
6. Google Play em faixa de teste; depois App Store; depois Windows.

## Fontes (consultadas em 30/12/2026)

As regras das lojas mudam: confira de novo antes de implementar.

1. Qt: <https://doc.qt.io/qt-6/qtdoc-demos-hangman-example.html>
2. Política de pagamentos do Google Play: <https://support.google.com/googleplay/android-developer/answer/9858738>
3. Prazos da Play Billing: <https://developer.android.com/google/play/billing/deprecation-faq>
4. Nível de API exigido: <https://support.google.com/googleplay/android-developer/answer/11926878?hl=pt-BR>
5. Páginas de 16 KB: <https://developer.android.com/guide/practices/page-sizes>
6. Qt e o Android 15/16: <https://www.qt.io/blog/android-15-and-16-support>
7. Restauração de compras, resposta da equipe da App Store: <https://developer.apple.com/forums/thread/690048>
8. Assinaturas na Microsoft Store: <https://learn.microsoft.com/en-us/windows/uwp/monetize/enable-subscription-add-ons-for-your-app>
9. Estados da assinatura na Play: <https://developers.google.com/android-publisher/api-ref/rest/v3/purchases.subscriptionsv2>
10. Ciclo de vida da assinatura na Play: <https://developer.android.com/google/play/billing/lifecycle/subscriptions>
