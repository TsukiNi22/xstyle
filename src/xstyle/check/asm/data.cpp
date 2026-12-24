/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file data.cpp

File Description:
##  Assembly (NASM): data items (alignment, sizes, values)
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xstyle/check/asm/Asm.hpp"
#include "xstyle/Tools.hpp"
#include <unordered_map>
#include <unordered_set>
#include <functional>
#include <algorithm>
#include <optional>
#include <numeric>
#include <cctype>
#include <regex>

namespace xstyle::check::nasm { // namespace start

/* checks: data alignment */
// Preprocessor words that place no byte
static const std::unordered_set<std::string> NEUTRAL = {"%define", "%xdefine", "%assign", "%undef", "%macro", "%imacro", "%endmacro"};

_hot static long section_align_(const std::string& name) // alignment NASM (elf64) gives a section from its name alone (exact names only)
{
    static const std::unordered_map<std::string, long> aligns = {{".text", 16}, {".data", 4}, {".rodata", 4}, {".bss", 4}, {".tdata", 4}, {".tbss", 4},
        {".ldata", 4}, {".lrodata", 4}, {".lbss", 4}, {".preinit_array", 8}, {".init_array", 8}, {".fini_array", 8}};
    return aligns.contains(name) ? aligns.at(name) : 1;
}

_hot static std::vector<std::string> data_operands_(const std::string& argument) // operands of a db / dw ... line, split on the commas outside the strings
{
    std::vector<std::string> operands;
    std::string current;
    char quote = 0;

    for (std::size_t i = 0; i < argument.size(); ++i) {
        const char c = argument[i];
        if (quote != 0) {
            current += c;
            if (quote == '`' && c == '\\' && i + 1 < argument.size()) current += argument[++i];
            else if (c == quote) quote = 0;
            continue;
        }
        if (c == '\'' || c == '"' || c == '`') quote = c;
        if (c == ',') {
            operands.push_back(xstyle::trim(current));
            current.clear();
            continue;
        }
        current += c;
    }
    operands.push_back(xstyle::trim(current));
    return operands;
}

_hot static bool data_size_(const std::string& word, const std::string& argument, const Constants& constants, long& size, long& need, std::string& item) // bytes of a data line (db 1, 2 / resq N / times N dq 0) and the alignment its items need, false when not known
{
    static const std::unordered_map<char, std::pair<long, long>> units = {{'b', {1, 1}}, {'w', {2, 2}}, {'d', {4, 4}}, {'q', {8, 8}}, {'t', {10, 16}}, {'o', {16, 16}},
        {'y', {32, 32}}, {'z', {64, 64}}}; // size, alignment (a tword is a long double: 16)
    static const std::regex times(R"(^(.*?)\b(d[bwdqtoyz]|res[bwdqtoyz])\b(.*)$)", std::regex::icase);
    static const std::regex repeat(R"(\bdup\b)", std::regex::icase);
    std::smatch match;
    long count = 0;

    if (word == "times") {
        if (!std::regex_match(argument, match, times) || !evaluate_(match[1].str(), constants, count) || count < 0) return false;
        if (!data_size_(xstyle::lower(match[2].str()), xstyle::trim(match[3].str()), constants, size, need, item)) return false;
        size *= count;
        return true;
    }
    const bool reserve = word.starts_with("res");
    if ((reserve ? word.size() != 4 : word.size() != 2 || word[0] != 'd') || !units.contains(word.back())) return false;
    const auto [unit, alignment] = units.at(word.back());
    need = alignment;
    item = word;
    if (reserve) {
        if (!evaluate_(argument, constants, count) || count < 0) return false;
        size = count * unit;
        return true;
    }

    // One unit per operand, a string its characters padded to the unit
    size = 0;
    for (const std::string& operand: data_operands_(argument)) {
        if (operand.empty() || std::regex_search(operand, repeat)) return false;
        const char first = operand.front();
        if ((first != '\'' && first != '"' && first != '`') || operand.size() < 2 || operand.back() != first) {
            size += unit;
            continue;
        }
        long chars = 0;
        for (std::size_t k = 1; k + 1 < operand.size(); ++k, ++chars) {
            if (first != '`' || operand[k] != '\\') continue;
            ++k; // \n, \x41, \101: one byte
            if (k + 1 < operand.size() && operand[k] == 'x')
                for (int digit = 0; digit < 2 && k + 2 < operand.size() && std::isxdigit(static_cast<unsigned char>(operand[k + 1])); ++digit) ++k;
            else
                for (int digit = 0; digit < 2 && k + 2 < operand.size() && operand[k] >= '0' && operand[k] <= '7' && operand[k + 1] >= '0' && operand[k + 1] <= '7'; ++digit) ++k;
        }
        size += (chars + unit - 1) / unit * unit;
    }
    return true;
}

_hot static long ceil_power_(const long size) // smallest power of 2 >= size (3 -> 4)
{
    long power = 1;
    while (power < size) power <<= 1;
    return power;
}

_hot static bool has_string_(const std::string& argument)
{
    return argument.find_first_of("'\"`") != std::string::npos;
}

_hot static long block_need_(const AsmLine& line, const long size) // alignment keeping a reserved item of 2 to 8 bytes in one 8 bytes block (resb 3: 4), 1 for the others (a db list is an array of bytes)
{
    const bool reserve = line.word.starts_with("res") || line.word == "times";
    return reserve && size >= 2 && size <= 8 && !has_string_(line.argument) ? ceil_power_(size) : 1;
}

// A data label of a section (name: followed by its items, up to the next label)
struct DataOwner {
    std::string label;
    std::size_t line = 0;
    long size = 0;
    long need = 1; // alignment it needs: its items, a small item kept in one 8 bytes block
    bool known = true;
};

// The data labels of each section, with the sizes declared by the global lines
struct DataSections {
    std::unordered_map<std::string, std::pair<std::size_t, long>> declared; // global name:data N -> its line, N
    std::unordered_map<std::string, std::vector<DataOwner>> owners;
    std::unordered_map<std::string, bool> reorderable;
};

_hot static void declared_(const AsmLine& line, const std::size_t i, const Constants& constants, DataSections& sections) // global name:data N
{
    static const std::regex sized(R"(^\s*([A-Za-z_.?$@][\w.?$@#~]*)\s*:\s*(?:data|object)\s+(.+?)\s*$)", std::regex::icase);

    for (const std::string& symbol: xstyle::split(line.argument, ',')) {
        std::smatch match;
        long size = 0;
        if (std::regex_match(symbol, match, sized) && evaluate_(match[2].str(), constants, size)) sections.declared[match[1].str()] = {i, size};
    }
}

_hot static void owned_item_(const AsmLine& line, const Constants& constants, DataOwner* owner, bool& clean) // a data line added to its label
{
    long size = 0;
    long need = 1;
    std::string item;
    const bool known = data_size_(line.word, line.argument, constants, size, need, item);

    if (owner == nullptr || !known) {
        clean = false;
        if (owner != nullptr) owner->known = false;
        return;
    }
    owner->size += size;
    owner->need = std::max({owner->need, need, block_need_(line, size)});
}

_hot static DataSections data_sections_(const std::vector<AsmLine>& lines, const Constants& constants)
{
    DataSections sections;
    std::string current = ".text";
    DataOwner* owner = nullptr;
    bool skipping = false;

    for (std::size_t i = 0; i < lines.size(); ++i) {
        const AsmLine& line = lines[i];
        if (line.macro) continue;
        if (line.kind == Kind::Directive && line.word == "global") {
            declared_(line, i, constants, sections);
            continue;
        }
        if (line.kind == Kind::Section) {
            current = section_name_(line);
            owner = nullptr;
            skipping = false;
            sections.reorderable[current] = !sections.reorderable.contains(current); // a section opened twice: its items are not in one block
            continue;
        }
        bool& clean = sections.reorderable.try_emplace(current, true).first->second;
        if (line.kind == Kind::Directive) {
            if (line.word == "struc" || line.word == "absolute") skipping = true;
            if (line.word == "endstruc") skipping = false;
            if (line.word == "align" || line.word == "alignb" || line.word == "istruc") {
                owner = nullptr;
                clean = false;
            }
            continue;
        }
        if (skipping) continue;
        if (line.kind == Kind::Preprocessor) {
            if (!NEUTRAL.contains(line.word)) {
                owner = nullptr;
                clean = false;
            }
            continue;
        }
        if (line.kind == Kind::Data && line.word == "equ") continue;
        if ((line.kind == Kind::Code || line.kind == Kind::Data) && !line.label.empty() && !line.label.starts_with(".")) {
            sections.owners[current].push_back({line.label, i});
            owner = &sections.owners[current].back();
        }
        if (line.kind == Kind::Code) {
            if (!line.mnemonic.empty()) {
                owner = nullptr;
                clean = false;
            }
            continue;
        }
        if (line.kind == Kind::Data) owned_item_(line, constants, owner, clean);
    }
    return sections;
}

// global name:data N: N must be the bytes reserved after name (a C extern reads N bytes, a copy relocation copies N)
_hot static void declared_sizes_(const xstyle::SourceFile& file, const DataSections& sections, xstyle::check::Issues& issues)
{
    for (const auto &[section, list]: sections.owners)
        for (const DataOwner& entry: list) {
            if (!sections.declared.contains(entry.label) || !entry.known) continue;
            const auto [line, size] = sections.declared.at(entry.label);
            if (size == entry.size) continue;
            const std::size_t column = file.getLines()[line].find(entry.label);
            issues.add(file, line, column == std::string::npos ? 0 : column, "ASM-DATA-SIZE", "global " + entry.label + ":data " +
                std::to_string(size) + " but " + entry.label + " holds " + std::to_string(entry.size) + " bytes (" + section + ", line " + std::to_string(entry.line + 1) + ")",
                entry.label + ":data " + std::to_string(entry.size) + " (or the size of its items)");
        }
}

// An order without padding: the first one (from the current order) where every item lands aligned, 8 labels at most (8! orders)
_hot static std::unordered_map<std::string, std::string> data_orders_(DataSections& sections, const std::unordered_map<std::string, long>& aligns)
{
    std::unordered_map<std::string, std::string> orders;

    for (const auto &[section, list]: sections.owners) {
        if (!sections.reorderable[section] || list.size() < 2 || list.size() > 8) continue;
        if (!std::all_of(list.begin(), list.end(), [](const DataOwner& entry) {return entry.known;})) continue;
        std::vector<std::size_t> order(list.size());
        std::iota(order.begin(), order.end(), 0);
        const std::function<bool()> fits = [&list, &order] {
            long offset = 0;
            for (const std::size_t index: order) {
                if (offset % list[index].need != 0) return false;
                offset += list[index].size;
            }
            return true;
        };
        if (fits()) continue; // already without padding (the section alignment is reported apart)
        bool found = false;
        while (!found && std::next_permutation(order.begin(), order.end())) found = fits();
        if (!found) continue;
        std::string names;
        long need = 1;
        for (const std::size_t index: order) {
            names += (names.empty() ? "" : ", ") + list[index].label;
            need = std::max(need, list[index].need);
        }
        const long base = aligns.contains(section) ? aligns.at(section) : 1;
        orders[section] = "reorder " + section + ": " + names + (base < need ? " + section " + section + " align=" + std::to_string(need) : "");
    }
    return orders;
}

_hot static void data_values_(const xstyle::SourceFile& file, const std::size_t i, const AsmLine& line, const std::size_t column, xstyle::check::Issues& issues,
    const Constants& constants) // a db / dw / dd value that does not fit its unit (db 256): NASM only warns and truncates it
{
    static const std::regex times(R"(^(.*?)\b(d[bwd])\b(.*)$)", std::regex::icase);
    static const std::unordered_map<std::string, std::pair<int, std::string>> units = {{"db", {8, "byte"}}, {"dw", {16, "word"}}, {"dd", {32, "dword"}}};
    std::string word = line.word;
    std::string argument = line.argument;
    std::smatch match;

    if (word == "times") {
        if (!std::regex_match(line.argument, match, times)) return;
        word = xstyle::lower(match[2].str());
        argument = xstyle::trim(match[3].str());
    }
    if (!units.contains(word)) return;
    const auto &[bits, name] = units.at(word);
    const long low = -(1L << (bits - 1));
    const long high = (1L << bits) - 1;
    for (const std::string& operand: data_operands_(argument)) {
        long value = 0;
        if (operand.empty() || has_string_(operand) || !evaluate_(operand, constants, value) || (value >= low && value <= high)) continue;
        issues.add(file, i, column, "ASM-DATA-OVERFLOW", word + " " + operand + (operand == std::to_string(value) ? "" : " (" + std::to_string(value) + ")") + " does not fit in a " + name + " (" +
            std::to_string(low) + " to " + std::to_string(high) + "): NASM keeps the low " + std::to_string(bits / 8) + " byte(s)", "a larger unit or a value in range");
    }
}

// Where the next data item of a section starts
struct Place {
    std::optional<long> offset; // bytes from a point aligned on base, none when not known
    long base = 1;
    bool start = true; // base is the alignment of the section (not an align after an unknown size)
    bool reported = false; // alignment of the section already reported
};

// A data item being checked
struct DataItem {
    const std::string& section;
    std::size_t line;
    std::size_t column;
    const std::string& indent;
    const std::string& order; // reorder of its section without padding, empty if none
    const std::string& name; // db, resq label
    const std::string& keyword; // "align " | "alignb "
    long size;
    long need;
};

_hot static long power_(const std::string& value, const Constants& constants) // power of 2 of an align value (before its ,), 0 if not one
{
    long number = 0;
    const std::string first = xstyle::trim(value.substr(0, value.find(',')));
    return evaluate_(first, constants, number) && number > 0 && (number & (number - 1)) == 0 ? number : 0L;
}

// Alignment of each section: its name, align=N, every align / alignb in it (NASM raises the section to it)
_hot static std::unordered_map<std::string, long> section_aligns_(const std::vector<AsmLine>& lines, const Constants& constants)
{
    static const std::regex attribute(R"(\balign\s*=\s*(\S+))", std::regex::icase);
    std::unordered_map<std::string, long> aligns;
    std::string current = ".text";

    aligns[current] = section_align_(current);
    for (const AsmLine& line: lines) {
        if (line.macro) continue;
        if (line.kind == Kind::Section) {
            current = section_name_(line);
            if (!aligns.contains(current)) aligns[current] = section_align_(current);
            std::smatch match;
            if (std::regex_search(line.argument, match, attribute)) aligns[current] = std::max(aligns[current], power_(match[1].str(), constants));
        } else if (line.kind == Kind::Directive && (line.word == "align" || line.word == "alignb")) {
            aligns[current] = std::max(aligns[current], power_(line.argument, constants));
        }
    }
    return aligns;
}

_hot static void place_directive_(const AsmLine& line, const Constants& constants, Place& place) // istruc, align, alignb
{
    if (line.word == "istruc") place.offset.reset();
    if (line.word != "align" && line.word != "alignb") return;
    const long n = power_(line.argument, constants);
    if (n == 0) place.offset.reset();
    else if (!place.offset || n > place.base) place = {0, n, false, place.reported};
    else place.offset = (*place.offset + n - 1) / n * n;
}

_hot static xstyle::Fix before_(const DataItem& item, const std::string& directive) // the directive added before the item
{
    xstyle::Fix fix = xstyle::check::replace_lines(item.line, 0, {item.indent + directive});
    fix.unsafe = true; // the items after it move: an access by label + offset changes
    return fix;
}

_hot static bool data_align_(const xstyle::SourceFile& file, const DataItem& item, Place& place, xstyle::check::Issues& issues) // true when reported
{
    const long need = item.need;
    const long offset = *place.offset;
    const long bit = offset == 0 ? need : offset & -offset;
    const std::string directive = item.keyword + std::to_string(need);
    const xstyle::Fix fix = before_(item, directive);

    if (bit < need) {
        issues.add(file, item.line, item.column, "ASM-DATA-ALIGN", item.name + " at offset " + std::to_string(offset) + " of " + item.section + ": aligned on " +
            std::to_string(std::min(bit, place.base)) + " only, needs " + std::to_string(need), directive + " before it (or " + (item.order.empty() ? "the larger items first" : item.order) + ")", fix);
    } else if (place.base < need && place.start && !place.reported) {
        place.reported = true;
        issues.add(file, item.line, item.column, "ASM-DATA-ALIGN", item.name + " needs " + std::to_string(need) + " but section " + item.section + " is aligned on " +
            std::to_string(place.base) + " only" + (section_align_(item.section) == place.base ? " (NASM default)" : ""), "section " + item.section + " align=" + std::to_string(need) +
            " (or " + directive + " before it)", fix);
    } else if (place.base < need && !place.start) {
        issues.add(file, item.line, item.column, "ASM-DATA-ALIGN", item.name + " after an align " + std::to_string(place.base) + ": aligned on " +
            std::to_string(place.base) + " only, needs " + std::to_string(need), directive + " before it", fix);
    } else {
        return false;
    }
    return true;
}

// A small item across two 8 bytes blocks: read / written in two parts, not atomic, a split lock when the line of cache is crossed
_hot static void data_straddle_(const xstyle::SourceFile& file, const DataItem& item, const long block, Place& place, xstyle::check::Issues& issues)
{
    const long size = item.size;
    const long offset = *place.offset;
    const long worst = place.base >= 8 ? offset % 8 : offset % place.base + 8 - place.base; // the farthest it can start in its block, the section placed anywhere it may be

    if (worst + size <= 8) return;
    const std::string directive = item.keyword + std::to_string(block);
    const xstyle::Fix fix = before_(item, directive);
    if (place.base >= 8 || offset % 8 + size > 8) {
        issues.add(file, item.line, item.column, "ASM-DATA-STRADDLE", item.name + " (" + std::to_string(size) + " bytes) at offset " + std::to_string(offset) +
            " of " + item.section + " crosses an 8 bytes boundary (bytes " + std::to_string(offset % 8) + " to " + std::to_string(offset % 8 + size - 1) + " of its block)",
            directive + " before it (or " + (item.order.empty() ? "the larger items first" : item.order) + ")", fix);
    } else if (!place.reported) {
        place.reported = place.start;
        issues.add(file, item.line, item.column, "ASM-DATA-STRADDLE", item.name + " (" + std::to_string(size) + " bytes) at offset " + std::to_string(offset) +
            " can cross an 8 bytes boundary: " + (place.start ? "section " + item.section + " is" : "it follows an align " + std::to_string(place.base) + ",") +
            " aligned on " + std::to_string(place.base) + " only" + (place.start && section_align_(item.section) == place.base ? " (NASM default)" : ""),
            (place.start ? "section " + item.section + " align=8 (or " + directive + " before it)" : directive + " before it"), fix);
    }
}

// A data line of a section: its values, its alignment, the place of the next one
_hot static void data_item_(const xstyle::SourceFile& file, const std::size_t i, const AsmLine& line, const std::string& section,
    const std::unordered_map<std::string, std::string>& orders, const Constants& constants, Place& place, xstyle::check::Issues& issues)
{
    const std::string& text = file.getLines()[i];
    long size = 0;
    long need = 1;
    std::string word;
    const bool known = data_size_(line.word, line.argument, constants, size, need, word);
    const std::string indent = text.substr(0, text.find_first_not_of(" \t"));
    const std::size_t column = line.label.empty() ? indent.size() : line.labelColumn;
    const std::string order = orders.contains(section) ? orders.at(section) : "";

    data_values_(file, i, line, column, issues, constants);
    const std::string name = word + (line.label.empty() ? "" : " " + line.label);
    const std::string keyword = word.starts_with("res") ? "alignb " : "align ";
    const DataItem item{section, i, column, indent, order, name, keyword, size, need};
    const bool reported = place.offset && need > 1 && !word.empty() && data_align_(file, item, place, issues);
    if (!reported && place.offset && known && block_need_(line, size) > 1 && !word.empty()) data_straddle_(file, item, block_need_(line, size), place, issues);
    if (known && place.offset) place.offset = *place.offset + size;
    else place.offset.reset();
}

_hot void data_(const xstyle::SourceFile& file, const std::vector<AsmLine>& lines, const Constants& constants, xstyle::check::Issues& issues)
{
    // Where each data item starts in its section: an item not aligned on its size (dq: 8) reported, the alignment of the section included (NASM: .data / .bss 4)
    // A small item (2 to 8 bytes) must stay in one 8 bytes block (resb 7 then resb 2: its 2 bytes on two qwords)
    std::unordered_map<std::string, long> aligns = section_aligns_(lines, constants);
    DataSections sections = data_sections_(lines, constants);
    declared_sizes_(file, sections, issues);
    const std::unordered_map<std::string, std::string> orders = data_orders_(sections, aligns);

    std::unordered_map<std::string, Place> places;
    std::string current = ".text";
    places[current] = {0, aligns[current]};
    bool skipping = false; // struc ... endstruc, absolute
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const AsmLine& line = lines[i];
        if (line.macro) continue;
        if (line.kind == Kind::Section) {
            current = section_name_(line);
            skipping = false;
            if (!places.contains(current)) places[current] = {0, aligns[current]};
            continue;
        }
        Place& place = places[current];
        if (line.kind == Kind::Directive) {
            if (line.word == "struc" || line.word == "absolute") skipping = true;
            if (line.word == "endstruc") skipping = false;
            if (!skipping) place_directive_(line, constants, place);
            continue;
        }
        if (skipping) continue;
        if (line.kind == Kind::Preprocessor) {
            if (!NEUTRAL.contains(line.word)) place.offset.reset();
            continue;
        }
        if (line.kind == Kind::Code) {
            if (!line.mnemonic.empty()) place.offset.reset(); // an instruction or a macro: size not known
            continue;
        }
        if (line.kind == Kind::Data && line.word != "equ") data_item_(file, i, line, current, orders, constants, place, issues);
    }
}

} // namespace end
