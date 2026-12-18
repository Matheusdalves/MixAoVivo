// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.
//
// Servidor da página de venda. Roda como Netlify Function (netlify/functions/api.mjs chama loja.fetch).
// Planos: MENSAL (assinatura no cartão, cobra todo mês), ANUAL (paga uma vez, vale 1 ano) e VITALICIO (paga uma vez).
// Em todos, o 1º computador sai pelo preço cheio e cada computador a mais pela metade.
//   GET  /api/preco    -> preços (para a página mostrar)
//   GET  /api/baixar?sistema=windows|mac -> manda direto para o instalador da versão mais nova (lê o versao.json)
//   POST /api/comprar  -> anual ou vitalício: cria o pagamento (Pix ou cartão) e devolve o link
//   POST /api/assinar  -> mensal: cria a assinatura no cartão e devolve o link
//   POST /api/chave    -> confere a compra/assinatura e devolve a chave do computador
//   POST /api/teste    -> teste grátis de 7 dias COM CARTÃO: assinatura mensal ou anual com 7 dias grátis no começo.
//                         Passados os 7 dias o Mercado Pago cobra sozinho. Um teste por computador, por conta do
//                         Mercado Pago e por e-mail (trava por IP opcional: LIMITE_TESTES_POR_IP).
//   POST /api/renovar  -> o app pede sozinho uma chave nova (mensal e anual), se o plano estiver em dia
// Segredos (nunca no código): MP_ACCESS_TOKEN e DONO_CHAVE, nas variáveis de ambiente do site na Netlify.
// env.LICENCAS é o armazenamento (Netlify Blobs) com get(chave, "json"?) e put(chave, texto).

import { gerarChave, gerarChaveMensal, normalizarCodigo, limparNome } from "./licenca.js";

const MP = "https://api.mercadopago.com";
const DIAS = 86400000;
const MAX_LICENCAS = 10;
const json = (dados, status = 200) =>
  new Response(JSON.stringify(dados), { status, headers: { "content-type": "application/json; charset=utf-8" } });

const PLANOS = { v: "vitalício", a: "anual", m: "mensal" };
const precoBase = (env, p) => Number({ v: env.PRECO_VITALICIO, a: env.PRECO_ANUAL, m: env.PRECO_MENSAL }[p] || 0);
const centavos = v => Math.round(v * 100) / 100;
// 1º computador pelo preço cheio, cada um a mais pela metade. Quem já é cliente paga metade em todos.
const total = (env, p, n, jaCliente) => centavos(jaCliente ? n * precoBase(env, p) / 2 : precoBase(env, p) * (n + 1) / 2);

// Referência gravada no Mercado Pago: MAV-<plano v|a|m>-<computadores>-<c compra nova | x já cliente | t teste grátis>-<uuid>
const lerRef = r => {
  const m = /^MAV-([vam])-(\d{1,2})-([cxt])-[0-9a-f-]{36}$/.exec(String(r || ""));
  return m ? { plano: m[1], n: +m[2], jaCliente: m[3] === "x", teste: m[3] === "t" } : null;
};
// É assinatura (cobrança automática no cartão)? Mensal sempre; anual só quando começou pelo teste grátis.
const ehAssinatura = info => info.plano === "m" || info.teste;
const ymd = t => new Date(t).toISOString().slice(0, 10).replace(/-/g, "");

async function mp(env, caminho, opcoes = {}) {
  const r = await fetch(MP + caminho, {
    ...opcoes,
    headers: { authorization: `Bearer ${env.MP_ACCESS_TOKEN}`, "content-type": "application/json", ...(opcoes.headers || {}) },
  });
  if (r.status === 404) return null;
  if (!r.ok) throw new Error(`Mercado Pago respondeu ${r.status}`);
  return r.json();
}

const quantidade = q => Math.min(MAX_LICENCAS, Math.max(1, parseInt(q) || 1));

// Cliente que já comprou (qualquer plano) informa o número do pagamento ou da assinatura anterior.
async function ehCliente(env, numero) {
  if (!numero) return false;
  const c = await acharCompra(env, { numero: String(numero).trim() }).catch(() => null);
  return !!(c && c.ok);
}

async function comprar(req, env) {
  const site = new URL(req.url).origin;
  const corpo = await req.json().catch(() => ({}));
  const plano = corpo.plano === "a" ? "a" : "v";
  const n = quantidade(corpo.quantidade);
  const jaCliente = await ehCliente(env, corpo.compraAnterior);
  if (corpo.compraAnterior && !jaCliente) return json({ erro: "Não achei essa compra anterior. Confira o número." }, 404);
  const ref = `MAV-${plano}-${n}-${jaCliente ? "x" : "c"}-${crypto.randomUUID()}`;
  const volta = `${site}/obrigado.html?ref=${ref}`;
  const pref = await mp(env, "/checkout/preferences", {
    method: "POST",
    headers: { "x-idempotency-key": ref },
    body: JSON.stringify({
      items: [{ id: `mix-ao-vivo-${plano}`, title: `Mix Ao Vivo ${PLANOS[plano]}: ${n} computador(es)`, quantity: 1,
                unit_price: total(env, plano, n, jaCliente), currency_id: "BRL" }],
      external_reference: ref,
      back_urls: { success: volta, pending: volta, failure: `${site}/#comprar` },
      auto_return: "approved",
      statement_descriptor: "MIXAOVIVO",
    }),
  });
  return json({ link: pref.init_point, ref, total: total(env, plano, n, jaCliente) });
}

async function assinar(req, env) {
  const site = new URL(req.url).origin;
  const corpo = await req.json().catch(() => ({}));
  const email = String(corpo.email || "").trim();
  if (!/^[^@\s]+@[^@\s]+\.[^@\s]+$/.test(email)) return json({ erro: "Informe seu e-mail (o mesmo da conta do Mercado Pago)." }, 400);
  const n = quantidade(corpo.quantidade);
  const jaCliente = await ehCliente(env, corpo.compraAnterior);
  if (corpo.compraAnterior && !jaCliente) return json({ erro: "Não achei essa compra anterior. Confira o número." }, 404);
  const ref = `MAV-m-${n}-${jaCliente ? "x" : "c"}-${crypto.randomUUID()}`;
  const ass = await mp(env, "/preapproval", {
    method: "POST",
    headers: { "x-idempotency-key": ref },
    body: JSON.stringify({
      reason: `Mix Ao Vivo mensal: ${n} computador(es)`,
      external_reference: ref,
      payer_email: email,
      back_url: `${site}/obrigado.html?ref=${ref}`,
      auto_recurring: { frequency: 1, frequency_type: "months", transaction_amount: total(env, "m", n, jaCliente), currency_id: "BRL" },
      status: "pending",
    }),
  });
  return json({ link: ass.init_point, ref, total: total(env, "m", n, jaCliente) });
}

/** Acha a compra (pagamento único) ou a assinatura e diz se está paga.
    Devolve { ok, aguardando, id, ref, vence } (vence = AAAAMMDD, vazio no vitalício). */
async function acharCompra(env, { numero, ref }) {
  let item = null, assinatura = false;
  const num = String(numero || "").trim();
  const r = lerRef(ref);
  if (/^\d{5,20}$/.test(num)) item = await mp(env, `/v1/payments/${num}`);
  else if (/^[0-9a-f]{20,40}$/i.test(num)) { item = await mp(env, `/preapproval/${num}`); assinatura = true; }
  else if (r && ehAssinatura(r)) { item = (await mp(env, `/preapproval/search?external_reference=${ref}`))?.results?.[0]; assinatura = true; }
  else if (r) {
    const lista = (await mp(env, `/v1/payments/search?external_reference=${ref}&sort=date_created&criteria=desc`))?.results || [];
    item = lista.find(p => p.status === "approved") || lista[0];
  }
  if (!item) return null;
  const info = lerRef(item.external_reference);
  if (!info) return { ok: false };
  const valor = Number(assinatura ? item.auto_recurring?.transaction_amount : item.transaction_amount);
  const pagoCerto = valor + 0.01 >= total(env, info.plano, info.n, info.jaCliente);
  const base = { id: `${assinatura ? "ass" : "pag"}:${item.id}`, numero: String(item.id), ref: item.external_reference, ...info };

  if (assinatura) {
    if (item.status === "pending") return { ...base, ok: false, aguardando: true };
    if (item.status !== "authorized" || !pagoCerto || !ehAssinatura(info)) return { ...base, ok: false };
    // vale até a próxima cobrança + 5 dias de folga
    const prox = Date.parse(item.next_payment_date || "") || Date.now() + 31 * DIAS;
    return { ...base, ok: true, vence: ymd(Math.max(prox, Date.now() + 2 * DIAS) + 5 * DIAS), email: item.payer_email,
             pagador: item.payer_id ? String(item.payer_id) : "" };
  }
  if (item.status === "pending" || item.status === "in_process") return { ...base, ok: false, aguardando: true };
  if (item.status !== "approved" || !pagoCerto || ehAssinatura(info)) return { ...base, ok: false };
  const vence = info.plano === "a" ? ymd(Date.parse(item.date_approved || item.date_created) + 365 * DIAS) : "";
  if (vence && vence < ymd(Date.now())) return { ...base, ok: false, vencido: true };
  return { ...base, ok: true, vence, email: item.payer?.email };
}

async function liberar(env, compra, codigo, nomeBruto) {
  const reg = (await env.LICENCAS.get(compra.id, "json")) || { email: compra.email || "", plano: compra.plano, computadores: {} };
  const ja = reg.computadores[codigo];
  if (!ja && Object.keys(reg.computadores).length >= compra.n)
    return json({ erro: `Essa compra já liberou ${compra.n} computador(es). Para liberar outro, compre mais uma licença pela metade do preço.` }, 409);
  const nome = ja?.nome || limparNome(nomeBruto || "cliente");
  const chave = compra.vence ? await gerarChaveMensal(env.DONO_CHAVE, codigo, nome, compra.vence)
                             : await gerarChave(env.DONO_CHAVE, codigo, nome);
  if (!ja) {
    reg.computadores[codigo] = { nome, quando: new Date().toISOString() };
    await env.LICENCAS.put(compra.id, JSON.stringify(reg));
  }
  if (compra.vence) await env.LICENCAS.put(`cod:${codigo}`, compra.numero);
  return json({ chave, nome, plano: PLANOS[compra.plano], vence: compra.vence || null });
}

async function chave(req, env) {
  const corpo = await req.json().catch(() => ({}));
  const reserva = lerRef(corpo.ref)?.teste ? await env.LICENCAS.get(`testeref:${corpo.ref}`, "json") : null;
  const codigo = normalizarCodigo(reserva?.codigo || corpo.codigo);
  if (!codigo) return json({ erro: "Código do computador inválido. Ele tem 16 letras e números, como K7QD-2MXA-9FJT-B4WE." }, 400);
  const compra = await acharCompra(env, { numero: corpo.pagamento, ref: corpo.ref });
  if (!compra) return json({ erro: "Não achei essa compra. Confira o número do pagamento." }, 404);
  if (compra.aguardando) return json({ aguardando: true, erro: "O pagamento ainda não foi confirmado. Assim que confirmar, a chave aparece aqui." }, 202);
  if (compra.vencido) return json({ erro: "Esse plano anual já venceu. Renove na página de venda." }, 403);
  if (!compra.ok) return json({ erro: "Essa compra não está aprovada para o Mix Ao Vivo." }, 403);
  if (compra.teste) {
    const r = await env.LICENCAS.get(`testeref:${compra.ref || ""}`, "json");
    if (r && r.codigo !== codigo) return json({ erro: "Esse teste grátis foi pedido para outro computador." }, 403);
    // Uma conta do Mercado Pago só pode fazer um teste: se já fez, cancela esta assinatura antes da cobrança.
    if (compra.pagador) {
      const antes = await env.LICENCAS.get(`testepagador:${compra.pagador}`);
      if (antes && antes !== compra.numero) {
        await mp(env, `/preapproval/${compra.numero}`, { method: "PUT", body: JSON.stringify({ status: "cancelled" }) });
        return json({ erro: "Essa conta do Mercado Pago já usou o teste grátis. A assinatura nova foi cancelada sem cobrança." }, 409);
      }
      await env.LICENCAS.put(`testepagador:${compra.pagador}`, compra.numero);
    }
  }
  return liberar(env, compra, codigo, corpo.nome);
}

// O app chama isto sozinho, em segundo plano, para trocar a chave que vence (mensal ou anual).
async function renovar(req, env) {
  const corpo = await req.json().catch(() => ({}));
  const codigo = normalizarCodigo(corpo.codigo);
  if (!codigo) return json({ erro: "código inválido" }, 400);
  const numero = await env.LICENCAS.get(`cod:${codigo}`);
  if (!numero) return json({ erro: "computador sem plano" }, 404);
  const compra = await acharCompra(env, { numero });
  if (!compra || !compra.ok) return json({ erro: "plano não está em dia" }, 403);
  return liberar(env, compra, codigo);
}

// Teste grátis com cartão. Antes de mandar para o checkout, confere se este computador, este e-mail e este IP
// ainda não usaram o teste. O código do computador fica guardado junto da compra, e a chave sai sozinha depois.
async function teste(req, env) {
  const site = new URL(req.url).origin;
  const corpo = await req.json().catch(() => ({}));
  const codigo = normalizarCodigo(corpo.codigo);
  if (!codigo) return json({ erro: "Abra o Mix Ao Vivo e copie o código do computador (16 letras e números)." }, 400);
  const email = String(corpo.email || "").trim().toLowerCase();
  if (!/^[^@\s]+@[^@\s]+\.[^@\s]+$/.test(email)) return json({ erro: "Informe seu e-mail (o mesmo da conta do Mercado Pago)." }, 400);
  const plano = corpo.plano === "a" ? "a" : "m";
  const ip = env.IP || req.headers.get("x-nf-client-connection-ip") || "";
  const jaUsou = "Este computador ou e-mail já usou o teste grátis. Escolha um plano para continuar.";
  if (await env.LICENCAS.get(`teste:${codigo}`)) return json({ erro: jaUsou }, 409);
  if (await env.LICENCAS.get(`testemail:${email}`)) return json({ erro: jaUsou }, 409);
  // Trava por IP: desligada por padrão (no Brasil muita gente divide o mesmo IP). Ligue com LIMITE_TESTES_POR_IP > 0.
  const limiteIp = Number(env.LIMITE_TESTES_POR_IP || 0);
  const usaIp = ip && limiteIp > 0;
  const ipReg = usaIp ? ((await env.LICENCAS.get(`testeip:${ip}`, "json")) || []) : [];
  if (usaIp && ipReg.length >= limiteIp) return json({ erro: jaUsou }, 409);

  const ref = `MAV-${plano}-1-t-${crypto.randomUUID()}`;
  const ass = await mp(env, "/preapproval", {
    method: "POST",
    headers: { "x-idempotency-key": ref },
    body: JSON.stringify({
      reason: `Mix Ao Vivo ${PLANOS[plano]} (7 dias grátis)`,
      external_reference: ref,
      payer_email: email,
      back_url: `${site}/obrigado.html?ref=${ref}`,
      auto_recurring: {
        frequency: plano === "a" ? 12 : 1, frequency_type: "months",
        transaction_amount: total(env, plano, 1, false), currency_id: "BRL",
        free_trial: { frequency: Number(env.DIAS_TESTE || 7), frequency_type: "days" },
      },
      status: "pending",
    }),
  });
  // Reserva o teste já agora: computador, e-mail e IP ficam marcados mesmo que a pessoa desista no checkout.
  const marca = JSON.stringify({ ref, quando: new Date().toISOString() });
  const ttl = { expirationTtl: Number(env.DIAS_BLOQUEIO_IP || 90) * 86400 };
  await env.LICENCAS.put(`teste:${codigo}`, marca);
  await env.LICENCAS.put(`testemail:${email}`, marca);
  if (usaIp) await env.LICENCAS.put(`testeip:${ip}`, JSON.stringify([...ipReg, ref]), ttl);
  await env.LICENCAS.put(`testeref:${ref}`, JSON.stringify({ codigo, email }));
  return json({ link: ass.init_point, ref });
}

// Instalador mais novo: o versao.json que sai junto com cada versão lista o .exe e o .dmg.
const VERSAO_JSON = "https://github.com/Matheusdalves/MixAoVivo-atualizacoes/releases/latest/download/versao.json";
let ultimaVersao = null, lidaEm = 0;
async function versaoAtual() {
  if (ultimaVersao && Date.now() - lidaEm < 10 * 60000) return ultimaVersao;
  const r = await fetch(VERSAO_JSON, { headers: { "user-agent": "MixAoVivo-site" } });
  if (!r.ok) throw new Error(`versao.json respondeu ${r.status}`);
  ultimaVersao = await r.json(); lidaEm = Date.now();
  return ultimaVersao;
}

const lojaAberta = env => String(env.LOJA_ABERTA ?? "1") === "1";

// Lista de espera enquanto a loja está fechada: guarda o e-mail (uma entrada por e-mail).
async function espera(req, env) {
  const corpo = await req.json().catch(() => ({}));
  const email = String(corpo.email || "").trim().toLowerCase();
  if (!/^[^@\s]+@[^@\s]+\.[^@\s]+$/.test(email) || email.length > 120) return json({ erro: "Informe um e-mail válido." }, 400);
  await env.LICENCAS.put(`espera:${email}`, JSON.stringify({ quando: new Date().toISOString() }));
  return json({ ok: true });
}

async function baixar(req) {
  const url = new URL(req.url);
  const ua = req.headers.get("user-agent") || "";
  const sistema = url.searchParams.get("sistema") || (/Mac OS X|Macintosh/i.test(ua) ? "mac" : "windows");
  const info = await versaoAtual();
  const fim = sistema === "mac" ? ".dmg" : ".exe";
  const arq = (info.files || []).find(f => String(f.name).toLowerCase().endsWith(fim));
  if (url.searchParams.has("info")) return json({ versao: info.version, arquivos: (info.files || []).map(f => ({ nome: f.name, tamanho: f.size })) });
  if (!arq || !/^https:\/\/github\.com\/Matheusdalves\/MixAoVivo-atualizacoes\//.test(arq.url))
    return json({ erro: "Instalador não encontrado." }, 404);
  return new Response(null, { status: 302, headers: { location: arq.url, "cache-control": "no-store" } });
}

export default {
  async fetch(req, env) {
    const { pathname } = new URL(req.url);
    try {
      if (pathname === "/api/baixar") return lojaAberta(env) ? await baixar(req) : json({ erro: "Em breve." }, 403);
      if (pathname === "/api/preco")
        return json({ vitalicio: precoBase(env, "v"), anual: precoBase(env, "a"), mensal: precoBase(env, "m"), aberta: lojaAberta(env) });
      if (req.method === "POST" && pathname === "/api/espera") return await espera(req, env);
      if (req.method === "POST" && !lojaAberta(env) && pathname !== "/api/renovar" && pathname !== "/api/chave")
        return json({ erro: "As vendas abrem em breve. Entre na lista de espera na página." }, 403);
      if (req.method === "POST") {
        if (pathname === "/api/comprar") return await comprar(req, env);
        if (pathname === "/api/assinar") return await assinar(req, env);
        if (pathname === "/api/chave") return await chave(req, env);
        if (pathname === "/api/renovar") return await renovar(req, env);
        if (pathname === "/api/teste") return await teste(req, env);
      }
    } catch (e) {
      console.log("erro", pathname, e.message);
      return json({ erro: "Algo deu errado do nosso lado. Tente de novo em alguns minutos." }, 502);
    }
    return json({ erro: "não encontrado" }, 404);
  },
};
