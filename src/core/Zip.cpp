#include "Zip.h"

#include <QCryptographicHash>
#include <QByteArray>
#include <QFile>
#include <QString>

#include <zlib.h>

#include <cstring>
#include <limits>

namespace sint {
namespace {

void put16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xff));
    out.push_back(static_cast<std::uint8_t>(v >> 8));
}

void put32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>((v >> (i * 8)) & 0xff));
}

std::uint16_t get16(const std::vector<std::uint8_t>& b, std::size_t p) {
    return static_cast<std::uint16_t>(b[p] | (b[p + 1] << 8));
}

std::uint32_t get32(const std::vector<std::uint8_t>& b, std::size_t p) {
    std::uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v |= static_cast<std::uint32_t>(b[p + i]) << (i * 8);
    return v;
}

bool deflateRaw(const std::vector<std::uint8_t>& in, std::vector<std::uint8_t>& out) {
    z_stream strm{};
    if (deflateInit2(&strm, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) != Z_OK)
        return false;
    out.resize(deflateBound(&strm, static_cast<uLong>(in.size())));
    strm.next_in = const_cast<Bytef*>(in.data());
    strm.avail_in = static_cast<uInt>(in.size());
    strm.next_out = out.data();
    strm.avail_out = static_cast<uInt>(out.size());
    const int r = deflate(&strm, Z_FINISH);
    const bool ok = (r == Z_STREAM_END);
    out.resize(strm.total_out);
    deflateEnd(&strm);
    return ok;
}

bool inflateRaw(const std::uint8_t* in, std::size_t inSize, std::uint32_t expectedSize,
                std::vector<std::uint8_t>& out) {
    z_stream strm{};
    if (inflateInit2(&strm, -15) != Z_OK) return false;
    out.assign(expectedSize, 0);
    strm.next_in = const_cast<Bytef*>(in);
    strm.avail_in = static_cast<uInt>(inSize);
    strm.next_out = out.data();
    strm.avail_out = static_cast<uInt>(out.size());
    const int r = inflate(&strm, Z_FINISH);
    const bool ok = (r == Z_STREAM_END && strm.total_out == expectedSize);
    inflateEnd(&strm);
    return ok;
}

}  // namespace

std::string sha256Hex(const std::uint8_t* data, std::size_t size) {
    const QByteArray digest = QCryptographicHash::hash(
        QByteArray(reinterpret_cast<const char*>(data), static_cast<int>(size)),
        QCryptographicHash::Sha256);
    return QString::fromLatin1(digest.toHex()).toStdString();
}

std::string sha256Hex(const std::vector<std::uint8_t>& data) {
    return sha256Hex(data.data(), data.size());
}

bool writeZip(const std::string& path, const std::vector<ZipEntry>& entries, std::string* error) {
    std::vector<std::uint8_t> out;
    std::vector<std::uint32_t> crc, compSize, uncompSize, offset;

    for (const auto& e : entries) {
        if (e.name.size() > 0xffff || e.data.size() > std::numeric_limits<std::uint32_t>::max()) {
            if (error) *error = "Voce troppo grande per il formato ZIP";
            return false;
        }
        offset.push_back(static_cast<std::uint32_t>(out.size()));
        std::vector<std::uint8_t> compressed;
        if (!deflateRaw(e.data, compressed)) {
            if (error) *error = "Compressione fallita per " + e.name;
            return false;
        }
        const std::uint32_t c = static_cast<std::uint32_t>(
            crc32(0, e.data.data(), static_cast<uInt>(e.data.size())));
        crc.push_back(c);
        compSize.push_back(static_cast<std::uint32_t>(compressed.size()));
        uncompSize.push_back(static_cast<std::uint32_t>(e.data.size()));

        put32(out, 0x04034b50);
        put16(out, 20);   // version needed
        put16(out, 0);    // flags
        put16(out, 8);    // deflate
        put16(out, 0);    // time
        put16(out, 0);    // date
        put32(out, c);
        put32(out, static_cast<std::uint32_t>(compressed.size()));
        put32(out, static_cast<std::uint32_t>(e.data.size()));
        put16(out, static_cast<std::uint16_t>(e.name.size()));
        put16(out, 0);
        out.insert(out.end(), e.name.begin(), e.name.end());
        out.insert(out.end(), compressed.begin(), compressed.end());
    }

    const std::uint32_t centralOffset = static_cast<std::uint32_t>(out.size());
    for (std::size_t i = 0; i < entries.size(); ++i) {
        put32(out, 0x02014b50);
        put16(out, 20);
        put16(out, 20);
        put16(out, 0);
        put16(out, 8);
        put16(out, 0);
        put16(out, 0);
        put32(out, crc[i]);
        put32(out, compSize[i]);
        put32(out, uncompSize[i]);
        put16(out, static_cast<std::uint16_t>(entries[i].name.size()));
        put16(out, 0);  // extra
        put16(out, 0);  // comment
        put16(out, 0);  // disk
        put16(out, 0);  // internal attrs
        put32(out, 0);  // external attrs
        put32(out, offset[i]);
        out.insert(out.end(), entries[i].name.begin(), entries[i].name.end());
    }
    const std::uint32_t centralSize = static_cast<std::uint32_t>(out.size()) - centralOffset;

    put32(out, 0x06054b50);
    put16(out, 0);
    put16(out, 0);
    put16(out, static_cast<std::uint16_t>(entries.size()));
    put16(out, static_cast<std::uint16_t>(entries.size()));
    put32(out, centralSize);
    put32(out, centralOffset);
    put16(out, 0);

    QFile f(QString::fromStdString(path));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = "Impossibile aprire il file di destinazione";
        return false;
    }
    if (f.write(reinterpret_cast<const char*>(out.data()), static_cast<qint64>(out.size())) !=
        static_cast<qint64>(out.size())) {
        if (error) *error = "Scrittura del file incompleta";
        return false;
    }
    f.close();
    return true;
}

bool readZip(const std::string& path, std::vector<ZipEntry>& entries, std::string* error) {
    QFile f(QString::fromStdString(path));
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = "Impossibile aprire il file";
        return false;
    }
    const QByteArray all = f.readAll();
    f.close();
    if (all.size() < 22) {
        if (error) *error = "File ZIP troppo corto o corrotto";
        return false;
    }
    std::vector<std::uint8_t> b(reinterpret_cast<const std::uint8_t*>(all.constData()),
                                reinterpret_cast<const std::uint8_t*>(all.constData()) + all.size());

    std::size_t eocd = std::string::npos;
    const std::size_t minPos = b.size() >= 65557 ? b.size() - 65557 : 0;
    for (std::size_t p = b.size() - 22;; --p) {
        if (get32(b, p) == 0x06054b50) { eocd = p; break; }
        if (p == minPos) break;
    }
    if (eocd == std::string::npos) {
        if (error) *error = "Fine dell'archivio ZIP non trovata";
        return false;
    }
    const int count = get16(b, eocd + 10);
    std::size_t central = get32(b, eocd + 16);

    entries.clear();
    entries.reserve(count);
    for (int i = 0; i < count; ++i) {
        if (central + 46 > b.size() || get32(b, central) != 0x02014b50) {
            if (error) *error = "Directory centrale ZIP corrotta";
            return false;
        }
        const int method = get16(b, central + 10);
        const std::uint32_t crc = get32(b, central + 16);
        const std::uint32_t compSize = get32(b, central + 20);
        const std::uint32_t uncompSize = get32(b, central + 24);
        const std::size_t nameLen = get16(b, central + 28);
        const std::size_t extraLen = get16(b, central + 30);
        const std::size_t commentLen = get16(b, central + 32);
        const std::size_t local = get32(b, central + 42);
        if (local + 30 > b.size() || get32(b, local) != 0x04034b50) {
            if (error) *error = "Intestazione locale ZIP corrotta";
            return false;
        }
        const std::size_t localNameLen = get16(b, local + 26);
        const std::size_t localExtraLen = get16(b, local + 28);
        const std::size_t dataPos = local + 30 + localNameLen + localExtraLen;
        if (dataPos + compSize > b.size()) {
            if (error) *error = "Dati ZIP troncati";
            return false;
        }
        ZipEntry entry;
        entry.name.assign(reinterpret_cast<const char*>(b.data() + central + 46), nameLen);
        const std::uint8_t* src = b.data() + dataPos;
        if (method == 0) {
            entry.data.assign(src, src + uncompSize);
        } else if (method == 8) {
            if (!inflateRaw(src, compSize, uncompSize, entry.data)) {
                if (error) *error = "Decompressione fallita per " + entry.name;
                return false;
            }
        } else {
            if (error) *error = "Metodo di compressione non supportato in " + entry.name;
            return false;
        }
        const std::uint32_t actual = static_cast<std::uint32_t>(
            crc32(0, entry.data.data(), static_cast<uInt>(entry.data.size())));
        if (actual != crc) {
            if (error) *error = "CRC non valido per " + entry.name;
            return false;
        }
        entries.push_back(std::move(entry));
        central += 46 + nameLen + extraLen + commentLen;
    }
    return true;
}

}  // namespace sint
