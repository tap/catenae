// Copyright 2026 Timothy Place
#include "grin/osc.h"

namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif
        namespace {
            constexpr std::size_t maximum  = 0x7ffffffcU;
            constexpr byte        marker[] = {'#', 'b', 'u', 'n', 'd', 'l', 'e', 0};
            constexpr std::size_t pad(std::size_t n) noexcept {
                return (n + 3U) & ~std::size_t{3};
            }
            bool valid(bytes b) noexcept {
                return b.data != nullptr || b.size == 0;
            }
            bool text(bytes b) noexcept {
                for (std::size_t i = 0; i < b.size; ++i) {
                    if (b.data[i] == 0 || b.data[i] > 127U) {
                        return false;
                    }
                }
                return true;
            }
            word get(const byte* p) noexcept {
                return (word{p[0]} << 24U) | (word{p[1]} << 16U) | (word{p[2]} << 8U) | word{p[3]};
            }
            void put(byte* p, word v) noexcept {
                p[0] = static_cast<byte>(v >> 24U);
                p[1] = static_cast<byte>(v >> 16U);
                p[2] = static_cast<byte>(v >> 8U);
                p[3] = static_cast<byte>(v);
            }
            void copy(byte* p, bytes b, std::size_t total) noexcept {
                for (std::size_t i = 0; i < b.size; ++i) {
                    p[i] = b.data[i];
                }
                for (std::size_t i = b.size; i < total; ++i) {
                    p[i] = 0;
                }
            }
            struct cursor {
                bytes       b;
                std::size_t pos;
                bool        take(std::size_t n) noexcept {
                    if (n > b.size - pos) {
                        return false;
                    }
                    pos += n;
                    return true;
                }
                fault field(std::size_t n, bytes& out) noexcept {
                    const auto start = pos;
                    if (n > maximum || !take(pad(n))) {
                        return fault::truncated;
                    }
                    for (auto i = start + n; i < pos; ++i) {
                        if (b.data[i] != 0) {
                            return fault::malformed;
                        }
                    }
                    out = {b.data + start, n};
                    return fault::none;
                }
                fault string(bytes& out) noexcept {
                    std::size_t n = 0;
                    while (n < b.size - pos && b.data[pos + n] != 0) {
                        ++n;
                    }
                    if (n == b.size - pos) {
                        return fault::truncated;
                    }
                    const auto f = field(n + 1U, out);
                    if (f != fault::none) {
                        return f;
                    }
                    --out.size;
                    return text(out) ? fault::none : fault::malformed;
                }
            };

            fault policy(char t, const limits& b, std::size_t& depth) noexcept {
                if (t == '[' || t == ']') {
                    if (!b.arrays) {
                        return fault::unsupported;
                    }
                    if (t == '[') {
                        if (++depth > b.array_depth) {
                            return fault::limit;
                        }
                    }
                    else {
                        if (!depth) {
                            return fault::malformed;
                        }
                        --depth;
                    }
                }
                else if (!b.extensions && t != 'i' && t != 'f' && t != 's' && t != 'b') {
                    return fault::unsupported;
                }
                return fault::none;
            }
            enum class kind { small, wide, string, blob, empty, unknown };
            kind classify(char tag) noexcept {
                switch (tag) {
                case 'i':
                case 'f':
                case 'c':
                case 'r':
                case 'm':
                    return kind::small;
                case 'h':
                case 't':
                case 'd':
                    return kind::wide;
                case 's':
                case 'S':
                    return kind::string;
                case 'b':
                    return kind::blob;
                case 'T':
                case 'F':
                case 'N':
                case 'I':
                case '[':
                case ']':
                    return kind::empty;
                default:
                    return kind::unknown;
                }
            }
            fault parse(cursor& c, char tag, argument& a) noexcept {
                a                = {tag, 0, {}};
                const auto start = c.pos;
                switch (classify(tag)) {
                case kind::small:
                    if (!c.take(4)) {
                        return fault::truncated;
                    }
                    a.bits = get(c.b.data + start);
                    break;
                case kind::wide:
                    if (!c.take(8)) {
                        return fault::truncated;
                    }
                    a.bits = (time_tag{get(c.b.data + start)} << 32U) | get(c.b.data + start + 4U);
                    break;
                case kind::string:
                    return c.string(a.data);
                case kind::blob:
                    if (!c.take(4)) {
                        return fault::truncated;
                    }
                    if (get(c.b.data + start) > 0x7fffffffU) {
                        return fault::malformed;
                    }
                    return c.field(get(c.b.data + start), a.data);
                case kind::empty:
                    break;
                case kind::unknown:
                    return fault::unsupported;
                }
                return fault::none;
            }
            fault measure(const argument& a, std::size_t& n) noexcept {
                switch (classify(a.tag)) {
                case kind::small:
                    if (a.bits > 0xffffffffU) {
                        return fault::malformed;
                    }
                    n = 4;
                    break;
                case kind::wide:
                    n = 8;
                    break;
                case kind::string:
                case kind::blob:
                    if (!valid(a.data)) {
                        return fault::invalid_storage;
                    }
                    if (a.data.size > maximum - 4U) {
                        return fault::limit;
                    }
                    if (a.tag != 'b' && !text(a.data)) {
                        return fault::malformed;
                    }
                    n = a.tag == 'b' ? pad(a.data.size) + 4U : pad(a.data.size + 1U);
                    break;
                case kind::empty:
                    n = 0;
                    break;
                case kind::unknown:
                    return fault::unsupported;
                }
                return fault::none;
            }
            std::size_t emit(byte* p, const argument& a) noexcept {
                switch (classify(a.tag)) {
                case kind::small:
                    put(p, static_cast<word>(a.bits));
                    return 4;
                case kind::wide:
                    put(p, static_cast<word>(a.bits >> 32U));
                    put(p + 4, static_cast<word>(a.bits));
                    return 8;
                case kind::string:
                    copy(p, a.data, pad(a.data.size + 1U));
                    return pad(a.data.size + 1U);
                case kind::blob:
                    put(p, static_cast<word>(a.data.size));
                    copy(p + 4, a.data, pad(a.data.size));
                    return 4U + pad(a.data.size);
                case kind::empty:
                case kind::unknown:
                    return 0;
                }
                return 0;
            }
        } // namespace

        result encode(storage destination, bytes path, const argument* args, std::size_t count, bytes& out,
                      limits bounds) noexcept {
            if (!valid(path) || (!args && count) || (!destination.data && destination.size)) {
                return {fault::invalid_storage, 0};
            }
            if (path.size > bounds.address || count > bounds.tags || path.size > maximum - 4U || count > maximum - 4U) {
                return {fault::limit, 0};
            }
            if (!path.size || path.data[0] != '/' || !text(path)) {
                return {fault::malformed, 0};
            }
            const auto prefix = pad(path.size + 1U);
            const auto types  = pad(count + 2U);
            if (types > maximum - prefix) {
                return {fault::limit, prefix};
            }
            std::size_t total = prefix + types;
            std::size_t depth = 0;
            for (std::size_t i = 0; i < count; ++i) {
                auto        f = policy(args[i].tag, bounds, depth);
                std::size_t n = 0;
                if (f == fault::none) {
                    f = measure(args[i], n);
                }
                if (f != fault::none) {
                    return {f, prefix + 1U + i};
                }
                if (n > maximum - total) {
                    return {fault::limit, total};
                }
                total += n;
            }
            if (depth) {
                return {fault::malformed, prefix};
            }
            if (total > bounds.packet) {
                return {fault::limit, total};
            }
            if (destination.size < total) {
                return {fault::no_space, total};
            }
            auto* const p = destination.data;
            copy(p, path, prefix);
            copy(p + prefix, {}, types);
            p[prefix] = ',';
            auto pos  = prefix + types;
            for (std::size_t i = 0; i < count; ++i) {
                p[prefix + 1U + i] = static_cast<byte>(args[i].tag);
                pos += emit(p + pos, args[i]);
            }
            out = {p, total};
            return {};
        }

        result decode(bytes packet, message& out, limits bounds) noexcept {
            if (!valid(packet)) {
                return {fault::invalid_storage, 0};
            }
            if (packet.size > maximum || packet.size > bounds.packet) {
                return {fault::limit, 0};
            }
            if (!packet.size || packet.size % 4U) {
                return {fault::malformed, 0};
            }
            cursor  c{packet, 0};
            message m{};
            auto    f = c.string(m.path);
            if (f != fault::none) {
                return {f, 0};
            }
            if (!m.path.size || m.path.data[0] != '/') {
                return {fault::malformed, 0};
            }
            if (m.path.size > bounds.address) {
                return {fault::limit, 0};
            }
            const auto prefix = c.pos;
            f                 = c.string(m.tags);
            if (f != fault::none) {
                return {f, prefix};
            }
            if (!m.tags.size || m.tags.data[0] != ',') {
                return {fault::malformed, prefix};
            }
            ++m.tags.data;
            --m.tags.size;
            if (m.tags.size > bounds.tags) {
                return {fault::limit, prefix};
            }
            m.payload         = {packet.data + c.pos, packet.size - c.pos};
            std::size_t depth = 0;
            for (std::size_t i = 0; i < m.tags.size; ++i) {
                const char tag = static_cast<char>(m.tags.data[i]);
                f              = policy(tag, bounds, depth);
                if (f != fault::none) {
                    return {f, prefix + 1U + i};
                }
                argument   a{};
                const auto start = c.pos;
                f                = parse(c, tag, a);
                if (f != fault::none) {
                    return {f, f == fault::unsupported ? prefix + 1U + i : start};
                }
            }
            if (depth || c.pos != packet.size) {
                return {fault::malformed, c.pos};
            }
            out = m;
            return {};
        }

        result arguments::next(argument& out) noexcept {
            if (!remaining.tags.size) {
                return {fault::truncated, 0};
            }
            if (!valid(remaining.tags) || !valid(remaining.payload)) {
                return {fault::invalid_storage, 0};
            }
            cursor     c{remaining.payload, 0};
            argument   candidate{};
            const auto f = parse(c, static_cast<char>(remaining.tags.data[0]), candidate);
            if (f != fault::none) {
                return {f, 0};
            }
            ++remaining.tags.data;
            --remaining.tags.size;
            if (c.pos) {
                remaining.payload.data += c.pos;
            }
            remaining.payload.size -= c.pos;
            out = candidate;
            return {};
        }

        namespace {
            result enter(bytes b, std::size_t offset, workspace w, std::size_t& depth, time_tag previous) noexcept {
                if (depth >= w.depth) {
                    return {fault::limit, offset};
                }
                if (b.size < 16U) {
                    return {fault::truncated, offset};
                }
                for (std::size_t i = 0; i < 8U; ++i) {
                    if (b.data[i] != marker[i]) {
                        return {fault::malformed, offset + i};
                    }
                }
                const auto date = (time_tag{get(b.data + 8)} << 32U) | get(b.data + 12);

                if (depth && previous != immediate && (date == immediate || date < previous)) {
                    return {fault::earlier_child, offset + 8U};
                }
                w.stack[depth++] = {{b.data + 16, b.size - 16U}, date, offset};
                return {};
            }
            result child(bytes root, bytes& rest, bytes& b, std::size_t& left) noexcept {
                const auto at = static_cast<std::size_t>(rest.data - root.data);
                if (!left) {
                    return {fault::limit, at};
                }
                --left;
                // Nonempty remainders are positive multiples of four.
                const word length = get(rest.data);
                if (!length || length % 4U || length > maximum) {
                    return {fault::malformed, at};
                }
                if (length > rest.size - 4U) {
                    return {fault::truncated, at};
                }
                b    = {rest.data + 4, length};
                rest = {b.data + length, rest.size - 4U - length};
                return {};
            }
            result valid_root(bytes root, workspace w, const limits& bounds) noexcept {
                if (!valid(root) || (!w.stack && w.depth)) {
                    return {fault::invalid_storage, 0};
                }
                if (root.size > maximum || root.size > bounds.packet) {
                    return {fault::limit, 0};
                }
                if (!root.size || root.size % 4U) {
                    return {fault::malformed, 0};
                }
                return {};
            }
            struct collector {
                traversal*  output;
                std::size_t count;
                bool        emit;
                result      collect(bytes b, std::size_t offset, const limits& bounds, std::size_t depth, time_tag date,
                                    std::size_t group) noexcept {
                    message    m{};
                    const auto decoded = decode(b, m, bounds);
                    if (!decoded) {
                        return {decoded.code, offset + decoded.offset};
                    }
                    if (output && emit) {
                        output->data[count] = {m, date, group, depth};
                    }
                    ++count;
                    return {};
                }
            };
            result walk(bytes root, workspace w, std::size_t& left, const limits& bounds, std::size_t depth,
                        time_tag parent, collector& sink) noexcept {
                const auto checked = valid_root(root, w, bounds);
                if (!checked) {
                    return result(checked);
                }
                const auto floor = depth;
                auto       b     = root;
                for (;;) {
                    const auto  offset = static_cast<std::size_t>(b.data - root.data);
                    const level top    = depth == floor ? level{{}, parent, 0} : w.stack[depth - 1U];
                    const auto  r      = b.data[0] == '#' ? enter(b, offset, w, depth, top.date)
                                                          : sink.collect(b, offset, bounds, depth, top.date, top.offset);
                    if (!r) {
                        return result(r);
                    }
                    while (depth > floor && !w.stack[depth - 1U].remaining.size) {
                        --depth;
                    }
                    if (depth == floor) {
                        return {};
                    }
                    const auto next = child(root, w.stack[depth - 1U].remaining, b, left);
                    if (!next) {
                        return result(next);
                    }
                }
            }
        } // namespace

        result inspect(bytes packet, workspace scratch, traversal& out, limits bounds) noexcept {
            if (!out.data && out.capacity) {
                return {fault::invalid_storage, 0};
            }
            auto       left = bounds.elements;
            collector  measure_only{};
            const auto r = walk(packet, scratch, left, bounds, 0, immediate, measure_only);
            if (!r) {
                return result(r);
            }
            if (measure_only.count > out.capacity) {
                return {fault::no_space, measure_only.count};
            }
            collector fill{&out, 0, true};
            left              = bounds.elements;
            const auto filled = walk(packet, scratch, left, bounds, 0, immediate, fill);
            if (filled) {
                out.used = fill.count;
            }
            return result(filled);
        }
        result validate(bytes packet, workspace scratch, limits bounds) noexcept {
            auto      left = bounds.elements;
            collector sink{};
            return walk(packet, scratch, left, bounds, 0, immediate, sink);
        }

        result bundle(storage destination, time_tag date, const bytes* packets, std::size_t count, workspace scratch,
                      bytes& out, limits bounds) noexcept {
            if ((!destination.data && destination.size) || (!packets && count) || (!scratch.stack && scratch.depth)) {
                return {fault::invalid_storage, 0};
            }
            if (count > bounds.elements || !scratch.depth) {
                return {fault::limit, 0};
            }
            std::size_t total = 16;
            auto        left  = bounds.elements - count;
            for (std::size_t i = 0; i < count; ++i) {
                if (maximum - total < 4U || packets[i].size > maximum - total - 4U) {
                    return {fault::limit, total};
                }
                collector  sink{};
                const auto r = walk(packets[i], scratch, left, bounds, 1, date, sink);
                if (!r) {
                    return {r.code, total + 4U + r.offset};
                }
                total += 4U + packets[i].size;
            }
            if (total > bounds.packet) {
                return {fault::limit, total};
            }
            if (total > destination.size) {
                return {fault::no_space, total};
            }
            auto* const p = destination.data;
            copy(p, {marker, 8}, 8);
            put(p + 8, static_cast<word>(date >> 32U));
            put(p + 12, static_cast<word>(date));
            std::size_t at = 16;
            for (std::size_t i = 0; i < count; ++i) {
                put(p + at, static_cast<word>(packets[i].size));
                copy(p + at + 4, packets[i], packets[i].size);
                at += 4U + packets[i].size;
            }
            out = {p, total};
            return {};
        }

    } // inline namespace
} // namespace grin
