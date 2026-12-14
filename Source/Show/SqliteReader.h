// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

#pragma once
#include <juce_core/juce_core.h>
#include "Common/Text.h"
#include <map>
#include <vector>

namespace mav
{

/** Leitor mínimo (só leitura) de arquivos SQLite 3.
    Usado para importar sessões do SuperRack (.sprk), que são bancos SQLite.
    Lê tabelas comuns (b-tree de tabela, com overflow). Não lê o arquivo -wal. */
class SqliteReader
{
public:
    struct Table
    {
        juce::StringArray columns;
        std::vector<std::vector<juce::var>> rows;

        int col (const juce::String& name) const { return columns.indexOf (name, true); }
        juce::var get (size_t row, const juce::String& name) const
        {
            const int c = col (name);
            if (c < 0 || row >= rows.size() || c >= (int) rows[row].size()) return {};
            return rows[row][(size_t) c];
        }
    };

    bool open (const juce::File& f, juce::String& error)
    {
        if (! f.loadFileAsData (data) || data.getSize() < 512)
        {
            error = "Não foi possível ler "_t + f.getFileName();
            return false;
        }
        auto* d = static_cast<const juce::uint8*> (data.getData());
        if (std::memcmp (d, "SQLite format 3\0", 16) != 0)
        {
            error = f.getFileName() + " não é uma sessão válida (formato desconhecido)"_t;
            return false;
        }
        pageSize = (int) (d[16] << 8 | d[17]);
        if (pageSize == 1) pageSize = 65536;
        usable = pageSize - d[20];
        if (pageSize < 512 || usable < 480) { error = "Sessão corrompida (página inválida)"_t; return false; }

        // esquema: sqlite_master (página 1)
        Table master;
        master.columns = { "type", "name", "tbl_name", "rootpage", "sql" };
        readTable (1, master, -1);
        for (size_t i = 0; i < master.rows.size(); ++i)
            if (master.get (i, "type").toString() == "table")
                schema[master.get (i, "name").toString()] = { (int) master.get (i, "rootpage"), master.get (i, "sql").toString() };
        if (schema.empty()) { error = "Sessão vazia ou corrompida"_t; return false; }
        return true;
    }

    bool hasTable (const juce::String& name) const { return schema.count (name) > 0; }

    Table read (const juce::String& name) const
    {
        Table t;
        auto it = schema.find (name);
        if (it == schema.end()) return t;
        int rowidCol = -1;
        t.columns = parseColumns (it->second.sql, rowidCol);
        const auto& sql = it->second.sql;
        if (sql.toUpperCase().contains ("WITHOUT ROWID"))
        {
            // WITHOUT ROWID: o registro guarda primeiro as colunas da PRIMARY KEY, depois as outras
            rowidCol = -1;
            const auto up = sql.toUpperCase();
            const int pk = up.indexOf ("PRIMARY KEY");
            const int a = sql.indexOfChar (pk, '('), b = sql.indexOfChar (a, ')');
            if (pk >= 0 && a > pk && b > a)
            {
                juce::StringArray order;
                for (auto c : juce::StringArray::fromTokens (sql.substring (a + 1, b), ",", ""))
                {
                    c = c.trim().upToFirstOccurrenceOf (" ", false, false).unquoted().removeCharacters ("[]`");
                    if (t.columns.contains (c, true)) order.add (c);
                }
                for (auto& c : t.columns) if (! order.contains (c, true)) order.add (c);
                t.columns = order;
            }
        }
        readTable (it->second.root, t, rowidCol);
        return t;
    }

private:
    struct Info { int root = 0; juce::String sql; };
    juce::MemoryBlock data;
    int pageSize = 4096, usable = 4096;
    std::map<juce::String, Info> schema;

    const juce::uint8* page (int n) const
    {
        const size_t off = (size_t) (n - 1) * (size_t) pageSize;
        if (n < 1 || off + (size_t) pageSize > data.getSize()) return nullptr;
        return static_cast<const juce::uint8*> (data.getData()) + off;
    }

    static juce::int64 varint (const juce::uint8* p, const juce::uint8* end, int& len)
    {
        juce::uint64 v = 0;
        for (int i = 0; i < 9 && p + i < end; ++i)
        {
            if (i == 8) { v = (v << 8) | p[i]; len = 9; return (juce::int64) v; }
            v = (v << 7) | (p[i] & 0x7f);
            if ((p[i] & 0x80) == 0) { len = i + 1; return (juce::int64) v; }
        }
        len = 1;
        return (juce::int64) v;
    }

    static int get16 (const juce::uint8* p) { return (p[0] << 8) | p[1]; }
    static juce::uint32 get32 (const juce::uint8* p) { return ((juce::uint32) p[0] << 24) | ((juce::uint32) p[1] << 16) | ((juce::uint32) p[2] << 8) | p[3]; }

    void readTable (int root, Table& t, int rowidCol) const
    {
        std::vector<int> stack { root };
        int guard = 0;
        // percorre em ordem (pilha invertida) para manter a ordem do rowid
        while (! stack.empty() && ++guard < 1000000)
        {
            const int pn = stack.back(); stack.pop_back();
            auto* pg = page (pn);
            if (pg == nullptr) continue;
            const int hdr = pn == 1 ? 100 : 0;
            const juce::uint8* h = pg + hdr;
            const int type = h[0];
            const int nCells = get16 (h + 3);
            if (type == 0x05)
            {
                const int right = (int) get32 (h + 8);
                std::vector<int> kids;
                for (int c = 0; c < nCells; ++c)
                {
                    const int off = get16 (h + 12 + 2 * c);
                    if (off + 4 > pageSize) continue;
                    kids.push_back ((int) get32 (pg + off));
                }
                kids.push_back (right);
                for (auto k = kids.rbegin(); k != kids.rend(); ++k) stack.push_back (*k);
            }
            else if (type == 0x0d)
            {
                for (int c = 0; c < nCells; ++c)
                {
                    const int off = get16 (h + 8 + 2 * c);
                    if (off <= 0 || off >= pageSize) continue;
                    readLeafCell (pg, off, t, rowidCol, false);
                }
            }
            else if (type == 0x02)
            {
                // índice interior (tabelas WITHOUT ROWID): cada célula tem filho à esquerda + uma linha completa
                const int right = (int) get32 (h + 8);
                if (right > 0) stack.push_back (right);
                for (int c = nCells - 1; c >= 0; --c)
                {
                    const int off = get16 (h + 12 + 2 * c);
                    if (off + 4 > pageSize) continue;
                    readLeafCell (pg, off + 4, t, rowidCol, true);
                    stack.push_back ((int) get32 (pg + off));
                }
            }
            else if (type == 0x0a)
            {
                for (int c = 0; c < nCells; ++c)
                {
                    const int off = get16 (h + 8 + 2 * c);
                    if (off <= 0 || off >= pageSize) continue;
                    readLeafCell (pg, off, t, rowidCol, true);
                }
            }
        }
    }

    void readLeafCell (const juce::uint8* pg, int off, Table& t, int rowidCol, bool index) const
    {
        const juce::uint8* end = pg + pageSize;
        const juce::uint8* p = pg + off;
        int n = 0;
        const juce::int64 payload = varint (p, end, n); p += n;
        juce::int64 rowid = 0;
        if (! index) { rowid = varint (p, end, n); p += n; }
        if (payload < 0 || payload > (juce::int64) data.getSize()) return;

        // parte local + páginas de overflow
        const int X = index ? ((usable - 12) * 64 / 255) - 23 : usable - 35;
        juce::int64 local = payload;
        if (payload > X)
        {
            const int M = ((usable - 12) * 32 / 255) - 23;
            const juce::int64 K = M + ((payload - M) % (usable - 4));
            local = K <= X ? K : M;
        }
        juce::MemoryBlock rec;
        if (p + local > end) return;
        rec.append (p, (size_t) local);
        if (local < payload)
        {
            int ov = (int) get32 (p + local);
            int guard = 0;
            while (ov != 0 && (juce::int64) rec.getSize() < payload && ++guard < 100000)
            {
                auto* op = page (ov);
                if (op == nullptr) break;
                const auto take = (size_t) juce::jmin ((juce::int64) (usable - 4), payload - (juce::int64) rec.getSize());
                rec.append (op + 4, take);
                ov = (int) get32 (op);
            }
        }
        t.rows.push_back (parseRecord (rec, rowid, rowidCol));
    }

    static std::vector<juce::var> parseRecord (const juce::MemoryBlock& rec, juce::int64 rowid, int rowidCol)
    {
        std::vector<juce::var> out;
        auto* b = static_cast<const juce::uint8*> (rec.getData());
        auto* end = b + rec.getSize();
        int n = 0;
        const juce::int64 hsize = varint (b, end, n);
        if (hsize <= 0 || hsize > (juce::int64) rec.getSize()) return out;
        const juce::uint8* hp = b + n;
        const juce::uint8* dp = b + hsize;
        while (hp < b + hsize)
        {
            const juce::int64 st = varint (hp, b + hsize, n); hp += n;
            auto readInt = [&] (int bytes) -> juce::int64
            {
                if (dp + bytes > end) { dp = end; return 0; }
                juce::int64 v = (dp[0] & 0x80) ? -1 : 0;
                for (int i = 0; i < bytes; ++i) v = (v << 8) | dp[i];
                dp += bytes;
                return v;
            };
            switch (st)
            {
                case 0: out.push_back ({}); break;
                case 1: out.push_back ((juce::int64) readInt (1)); break;
                case 2: out.push_back ((juce::int64) readInt (2)); break;
                case 3: out.push_back ((juce::int64) readInt (3)); break;
                case 4: out.push_back ((juce::int64) readInt (4)); break;
                case 5: out.push_back ((juce::int64) readInt (6)); break;
                case 6: out.push_back ((juce::int64) readInt (8)); break;
                case 7:
                {
                    const juce::uint64 bits = (juce::uint64) readInt (8);
                    double d; std::memcpy (&d, &bits, 8);
                    out.push_back (d);
                    break;
                }
                case 8: out.push_back ((juce::int64) 0); break;
                case 9: out.push_back ((juce::int64) 1); break;
                default:
                {
                    if (st < 12) { out.push_back ({}); break; }
                    const auto len = (size_t) ((st - (st & 1 ? 13 : 12)) / 2);
                    const auto avail = (size_t) juce::jmax ((juce::int64) 0, (juce::int64) (end - dp));
                    const auto l = juce::jmin (len, avail);
                    if (st & 1) out.push_back (juce::String::fromUTF8 ((const char*) dp, (int) l));
                    else        out.push_back (juce::var (juce::MemoryBlock (dp, l)));
                    dp += l;
                }
            }
        }
        if (rowidCol >= 0)
        {
            if ((int) out.size() <= rowidCol) out.resize ((size_t) rowidCol + 1);
            if (out[(size_t) rowidCol].isVoid()) out[(size_t) rowidCol] = rowid;
        }
        return out;
    }

    static juce::StringArray parseColumns (const juce::String& sql, int& rowidCol)
    {
        juce::StringArray cols;
        rowidCol = -1;
        const int a = sql.indexOfChar ('('), b = sql.lastIndexOfChar (')');
        if (a < 0 || b <= a) return cols;
        const auto body = sql.substring (a + 1, b);
        juce::StringArray parts;
        int depth = 0, start = 0;
        for (int i = 0; i < body.length(); ++i)
        {
            const auto ch = body[i];
            if (ch == '(') ++depth;
            else if (ch == ')') --depth;
            else if (ch == ',' && depth == 0) { parts.add (body.substring (start, i)); start = i + 1; }
        }
        parts.add (body.substring (start));
        for (auto p : parts)
        {
            p = p.trim();
            const auto first = p.upToFirstOccurrenceOf (" ", false, false).toUpperCase();
            if (first == "CONSTRAINT" || first == "PRIMARY" || first == "FOREIGN" || first == "UNIQUE" || first == "CHECK") continue;
            auto name = p.upToFirstOccurrenceOf (" ", false, false).trim().unquoted().removeCharacters ("[]`");
            const auto rest = p.fromFirstOccurrenceOf (" ", false, false).toUpperCase();
            if (rest.contains ("INTEGER") && rest.contains ("PRIMARY KEY")) rowidCol = cols.size();
            cols.add (name);
        }
        return cols;
    }
};

} // namespace mav
