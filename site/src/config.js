// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.
//
// Preços e regras da loja. Para mudar sem mexer no código, crie uma variável de ambiente com o mesmo nome na Netlify.
// Em todos os planos: 1º computador pelo preço cheio, cada computador a mais pela metade.
export const PRECOS = {
  PRECO_MENSAL: "19.90",       // assinatura no cartão, cobra todo mês
  PRECO_ANUAL: "159.90",       // paga uma vez, vale 1 ano
  PRECO_VITALICIO: "297.00",   // paga uma vez, não vence
  DIAS_TESTE: "7",             // teste grátis com cartão: cobra sozinho depois desses dias
  LIMITE_TESTES_POR_IP: "0",   // 0 = sem trava por IP
  DIAS_BLOQUEIO_IP: "90",
  LOJA_ABERTA: "0",            // "0" = download, teste e compra fechados (lista de espera); "1" = vendendo
};
