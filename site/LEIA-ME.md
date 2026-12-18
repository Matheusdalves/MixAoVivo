# Página de venda do Mix Ao Vivo (Netlify)

## O que tem aqui
- `public/`: a página de venda (`index.html` + prints em `img/`), o teste grátis (`teste.html`) e a página depois do
  pagamento (`obrigado.html`, onde a pessoa recebe a chave).
- `netlify/functions/api.mjs`: o servidor, que atende tudo em `/api/*`. Guarda as compras no Netlify Blobs.
- `src/loja.js`: as regras da loja (Mercado Pago, planos, teste grátis, chaves). `src/licenca.js` gera a chave igual
  ao app (testado com a chave pública do app). `src/config.js`: preços.

## Planos
- Mensal R$ 19,90 (assinatura no cartão), anual R$ 159,90 e vitalício R$ 297 (Pix ou cartão).
- 1º computador pelo preço cheio, cada um a mais pela metade; quem já é cliente paga metade em todos.
- Teste grátis de 7 dias **com cartão**: é uma assinatura (mensal ou anual) com 7 dias grátis no começo; depois o
  Mercado Pago cobra sozinho. Um teste por computador, por e-mail e por conta do Mercado Pago (IP desligado).
- Vitalício gera chave `MAV1` (não vence). Mensal, anual e teste geram `MAV2` (com data), que o app renova sozinho
  em `/api/renovar` enquanto o plano estiver em dia.
- Para mudar um preço sem mexer no código: crie na Netlify uma variável com o nome de `src/config.js` (ex.: `PRECO_ANUAL`).

## Colocar no ar (uma vez)
1. Crie a conta de vendedor no Mercado Pago e pegue o **Access Token de produção**
   (Mercado Pago > Suas integrações > sua aplicação > Credenciais de produção).
2. Em app.netlify.com: **Add new project > Import an existing project > GitHub**, escolha o repositório
   `Matheusdalves/MixAoVivo` e preencha:
   - **Branch to deploy:** `main` (a pasta `site/` chega na main junto com a versão do app que tem a chave;
     para testar antes, use `venda-planos`).
   - **Base directory:** `site` (o resto, publish `public` e functions, vem do `site/netlify.toml`).
   - **Project name:** `mixaovivo`, se estiver livre: o endereço fica `https://mixaovivo.netlify.app`.
   Depois disso, todo `git push` na branch escolhida publica o site sozinho.
3. Em **Site configuration > Environment variables**, crie (marcando "Contains secret values"):
   - `MP_ACCESS_TOKEN`: o Access Token do passo 1.
   - `DONO_CHAVE`: o conteúdo do arquivo `dono.chave` (uma linha só).
4. Faça um novo deploy (Deploys > Trigger deploy > Deploy project) para as variáveis valerem.
5. Teste: abra `https://<seu-site>/api/preco`; tem que aparecer os três preços.
6. Se o endereço final não for `https://mixaovivo.netlify.app`, troque `License::siteUrl` em
   `Source/Common/License.h` (branch `venda-planos`) antes de publicar a versão do app.

Os segredos ficam só na Netlify: nunca no código nem no GitHub. O Netlify Blobs já vem ligado em todo site, sem
configurar nada.

## Abrir as vendas
Enquanto `LOJA_ABERTA` for "0" (em `src/config.js`), o site mostra tudo mas troca o download, o teste e a compra por
uma lista de espera (os e-mails ficam no Netlify Blobs, com a chave `espera:<e-mail>`). Para abrir: crie na Netlify a
variável `LOJA_ABERTA` = `1` e faça um novo deploy.

## Antes de divulgar
A página só deve ir ao ar depois que sair a versão do app com a liberação por chave (branch `venda-planos`),
senão quem baixar usa o app sem pagar.
