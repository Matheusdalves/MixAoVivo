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
2. Em app.netlify.com: **Add new site > Deploy manually** e arraste esta pasta `site` inteira, ou ligue a um
   repositório do GitHub com esta pasta (base directory `site`). Dê o nome `mixaovivo` ao site, se estiver livre:
   o endereço fica `https://mixaovivo.netlify.app`.
3. Em **Site configuration > Environment variables**, crie (marcando "Contains secret values"):
   - `MP_ACCESS_TOKEN`: o Access Token do passo 1.
   - `DONO_CHAVE`: o conteúdo do arquivo `dono.chave` (uma linha só).
4. Faça um novo deploy (Deploys > Trigger deploy) para as variáveis valerem.
5. Teste: abra `https://<seu-site>/api/preco`; tem que aparecer os três preços.
6. Se o endereço final não for `https://mixaovivo.netlify.app`, troque `License::siteUrl` em
   `Source/Common/License.h` (branch `venda-planos`) antes de publicar a versão do app.

Os segredos ficam só na Netlify: nunca no código nem no GitHub. O Netlify Blobs já vem ligado em todo site, sem
configurar nada.

## Antes de divulgar
A página só deve ir ao ar depois que sair a versão do app com a liberação por chave (branch `venda-planos`),
senão quem baixar usa o app sem pagar.
