// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.
//
// Gera a chave MAV1 igual ao License::makeKey do app (JUCE RSAKey + BigInteger little-endian).

const ALFABETO = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";

export function normalizarCodigo(texto) {
  const s = String(texto || "").toUpperCase().split("").filter(c => ALFABETO.includes(c)).join("");
  if (s.length !== 16) return "";
  return `${s.slice(0, 4)}-${s.slice(4, 8)}-${s.slice(8, 12)}-${s.slice(12)}`;
}

export function limparNome(nome) {
  const s = String(nome || "").replace(/[\0\r\n\t]/g, "").trim();
  return s ? Array.from(s).slice(0, 60).join("") : "sem nome";
}

const leLE = bytes => { let v = 0n; for (let i = bytes.length - 1; i >= 0; i--) v = (v << 8n) | BigInt(bytes[i]); return v; };
const paraLE = v => { const out = []; while (v > 0n) { out.push(Number(v & 0xffn)); v >>= 8n; } return out.length ? out : [0]; };

function potMod(b, e, m) {
  let r = 1n; b %= m;
  while (e > 0n) { if (e & 1n) r = (r * b) % m; b = (b * b) % m; e >>= 1n; }
  return r;
}

// JUCE RSAKey::applyToValue (blocos em base n; para valores menores que n é um só bloco)
function aplicarChave(valor, [p1, p2]) {
  if (valor <= 0n) throw new Error("valor inválido");
  let resultado = 0n;
  while (valor !== 0n) { resultado *= p2; const resto = valor % p2; valor /= p2; resultado += potMod(resto, p1, p2); }
  return resultado;
}

const lerChaveRsa = texto => texto.trim().split(",").map(h => BigInt("0x" + h.trim()));

async function resumo(codigo, nome) {
  const h = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(`MAV1|${codigo}|${nome}`));
  return leLE(new Uint8Array(h));
}

const b64 = bytes => { let s = ""; for (const b of bytes) s += String.fromCharCode(b); return btoa(s); };

export async function gerarChave(chavePrivada, codigoBruto, nomeBruto) {
  const codigo = normalizarCodigo(codigoBruto);
  if (!codigo) throw new Error("código inválido");
  const nome = limparNome(nomeBruto);
  const assinatura = aplicarChave(await resumo(codigo, nome), lerChaveRsa(chavePrivada));
  const bytes = [...new TextEncoder().encode(nome), 0, ...paraLE(assinatura)];
  return "MAV1-" + b64(bytes);
}

export async function conferirChave(chavePublica, chave, codigoBruto) {
  const codigo = normalizarCodigo(codigoBruto);
  if (!chave.startsWith("MAV1-") || !codigo) return false;
  const bytes = Uint8Array.from(atob(chave.slice(5)), c => c.charCodeAt(0));
  const zero = bytes.indexOf(0);
  if (zero < 0 || zero >= bytes.length - 1) return false;
  const nome = new TextDecoder().decode(bytes.slice(0, zero));
  const valor = aplicarChave(leLE(bytes.slice(zero + 1)), lerChaveRsa(chavePublica));
  return valor === await resumo(codigo, nome);
}

// Chave da assinatura mensal: igual à MAV1, mas com a data em que vence (AAAAMMDD) assinada junto.
// Formato: "MAV2-" + base64(nome \0 AAAAMMDD \0 assinatura), assinatura de "MAV2|código|nome|AAAAMMDD".
export async function gerarChaveMensal(chavePrivada, codigoBruto, nomeBruto, venceEm) {
  const codigo = normalizarCodigo(codigoBruto);
  if (!codigo) throw new Error("código inválido");
  if (!/^\d{8}$/.test(venceEm)) throw new Error("data inválida");
  const nome = limparNome(nomeBruto);
  const h = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(`MAV2|${codigo}|${nome}|${venceEm}`));
  const assinatura = aplicarChave(leLE(new Uint8Array(h)), lerChaveRsa(chavePrivada));
  const bytes = [...new TextEncoder().encode(nome), 0, ...new TextEncoder().encode(venceEm), 0, ...paraLE(assinatura)];
  return "MAV2-" + b64(bytes);
}
