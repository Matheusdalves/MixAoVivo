// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.
//
// Netlify Function que atende tudo em /api/* (comprar, assinar, teste, chave, renovar, preco).

import { getStore } from "@netlify/blobs";
import loja from "../../src/loja.js";
import { PRECOS } from "../../src/config.js";

// Netlify Blobs no lugar do KV: guarda quem comprou, quais computadores liberou e quem já fez o teste grátis.
function armazenamento() {
  const store = getStore({ name: "licencas", consistency: "strong" });
  return {
    get: (chave, tipo) => store.get(chave, tipo === "json" ? { type: "json" } : undefined),
    put: (chave, valor) => store.set(chave, valor),
  };
}

const variavel = nome => Netlify.env.get(nome) ?? PRECOS[nome];

export default async (req, context) => {
  const env = new Proxy({}, { get: (_, nome) => {
    if (nome === "LICENCAS") return armazenamento();
    if (nome === "IP") return context.ip;
    return variavel(nome);
  } });
  return loja.fetch(req, env);
};

export const config = { path: "/api/*" };
