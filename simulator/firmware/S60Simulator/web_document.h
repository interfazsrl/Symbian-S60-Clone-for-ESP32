#pragma once
#include <string>
#include <vector>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#ifdef ARDUINO
#include <esp_heap_caps.h>
#endif

// Direct mode deliberately renders a bounded text/links/forms subset of HTML.
// No scripts execute. Page allocations live in PSRAM on the target.
namespace webdoc {
template <class ElementType> struct Allocator {
    using value_type = ElementType;
    Allocator() = default;

    template <class OtherType> Allocator(const Allocator<OtherType>&) {
    }

    ElementType* allocate(size_t elementCount) {
#ifdef ARDUINO
        return static_cast<ElementType*>(heap_caps_malloc(elementCount * sizeof(ElementType),
                                                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
#else
        return std::allocator<ElementType>{}.allocate(elementCount);
#endif
    }

    void deallocate(ElementType* pointer, size_t elementCount) {
#ifdef ARDUINO
        heap_caps_free(pointer);
#else
        std::allocator<ElementType>{}.deallocate(pointer, elementCount);
#endif
    }

    template <class OtherType> bool operator==(const Allocator<OtherType>&) const {
        return true;
    }

    template <class OtherType> bool operator!=(const Allocator<OtherType>&) const {
        return false;
    }
};

using Text = std::basic_string<char, std::char_traits<char>, Allocator<char>>;
template <class ElementType> using List = std::vector<ElementType, Allocator<ElementType>>;

inline Text lower(Text textValue) {
    for (char& character : textValue) {
        character = char(std::tolower(static_cast<unsigned char>(character)));
    }
    return textValue;
}

inline Text trim(Text textValue) {
    size_t firstNonSpace = textValue.find_first_not_of(" \r\n\t");
    size_t lastNonSpace = textValue.find_last_not_of(" \r\n\t");
    if (firstNonSpace == Text::npos) {
        return Text();
    } else {
        return textValue.substr(firstNonSpace, lastNonSpace - firstNonSpace + 1);
    }
}

inline bool valid(const Text& textValue) {
    auto schemeEnd = textValue.find("://");
    if (schemeEnd == Text::npos ||
        (textValue.substr(0, schemeEnd) != "http" && textValue.substr(0, schemeEnd) != "https") ||
        textValue.size() > 2048) {
        return false;
    }
    auto end = textValue.find_first_of("/?#", schemeEnd + 3);
    size_t hostLength;
    if (end == Text::npos) {
        hostLength = end;
    } else {
        hostLength = end - schemeEnd - 3;
    }
    Text host = textValue.substr(schemeEnd + 3, hostLength);
    if (host.empty() || host.find('@') != Text::npos) {
        return false;
    }
    for (unsigned char character : textValue) {
        if (character < 33 || character == 127 || character == '\\') {
            return false;
        }
    }
    return true;
}

inline Text resolve(const Text& base, Text referenceUrl) {
    referenceUrl = trim(referenceUrl);
    if (referenceUrl.empty()) {
        return base;
    }
    if (referenceUrl.find(':') < referenceUrl.find_first_of("/?#")) {
        if (valid(referenceUrl)) {
            return referenceUrl;
        } else {
            return Text();
        }
    }
    auto scheme = base.find("://");
    if (scheme == Text::npos) {
        return {};
    }
    if (referenceUrl.substr(0, 2) == "//") {
        referenceUrl = base.substr(0, scheme + 1) + referenceUrl;
        if (valid(referenceUrl)) {
            return referenceUrl;
        } else {
            return Text();
        }
    }
    auto start = base.find('/', scheme + 3);
    auto authEnd = base.find_first_of("/?#", scheme + 3);
    Text origin = base.substr(0, authEnd);
    Text clean = base.substr(0, base.find('#'));
    if (referenceUrl[0] == '#') {
        return clean + referenceUrl;
    }
    if (referenceUrl[0] == '?') {
        return clean.substr(0, clean.find('?')) + referenceUrl;
    }
    Text path;
    if (referenceUrl[0] == '/') {
        path = referenceUrl;
    } else {
        clean = clean.substr(0, clean.find('?'));
        if (start == Text::npos) {
            path = Text("/") + referenceUrl;
        } else {
            path = clean.substr(start, clean.rfind('/') - start + 1) + referenceUrl;
        }
    }
    auto suffix = path.find_first_of("?#");
    Text tail;
    if (suffix == Text::npos) {
        tail = Text();
    } else {
        tail = path.substr(suffix);
    }
    path = path.substr(0, suffix);
    List<Text> parts;
    size_t position = 0;
    while (position < path.size()) {
        size_t end = path.find('/', position);
        size_t segmentLength;
        if (end == Text::npos) {
            segmentLength = end;
        } else {
            segmentLength = end - position;
        }
        Text textValue = path.substr(position, segmentLength);
        if (textValue == "..") {
            if (!parts.empty()) {
                parts.pop_back();
            }
        } else if (!textValue.empty() && textValue != ".") {
            parts.push_back(textValue);
        }
        if (end == Text::npos) {
            break;
        }
        position = end + 1;
    }
    Text result = origin + "/";
    for (size_t index = 0; index < parts.size(); index = index + 1) {
        if (index) {
            result.push_back('/');
        }
        result.append(parts[index]);
    }
    if (path.size() > 1 && path.back() == '/' && result.back() != '/') {
        result.push_back('/');
    }
    result.append(tail);
    if (valid(result)) {
        return result;
    } else {
        return Text();
    }
}

inline Text encode(const Text& textValue) {
    Text output;
    const char* hex = "0123456789ABCDEF";
    for (unsigned char character : textValue) {
        if (std::isalnum(character) || character == '-' || character == '_' || character == '.' ||
            character == '~') {
            output.push_back(char(character));
        } else if (character == ' ') {
            output.push_back('+');
        } else {
            output.push_back('%');
            output.push_back(hex[character >> 4]);
            output.push_back(hex[character & 15]);
        }
    }
    return output;
}

inline Text entities(const Text& textValue) {
    Text output;
    for (size_t index = 0; index < textValue.size(); index = index + 1) {
        if (textValue[index] != '&') {
            output.push_back(textValue[index]);
            continue;
        }
        auto end = textValue.find(';', index + 1);
        if (end == Text::npos || end - index > 12) {
            output.push_back('&');
            continue;
        }
        Text otherTextValue = textValue.substr(index + 1, end - index - 1);
        unsigned codePoint = 0;
        if (otherTextValue == "amp") {
            codePoint = '&';
        } else if (otherTextValue == "lt") {
            codePoint = '<';
        } else if (otherTextValue == "gt") {
            codePoint = '>';
        } else if (otherTextValue == "quot") {
            codePoint = '"';
        } else if (otherTextValue == "apos" || otherTextValue == "#39") {
            codePoint = '\'';
        } else if (otherTextValue == "nbsp") {
            codePoint = ' ';
        } else if (otherTextValue.size() > 1 && otherTextValue[0] == '#') {
            if (otherTextValue[1] == 'x' || otherTextValue[1] == 'X') {
                codePoint = std::strtoul(otherTextValue.c_str() + 2, nullptr, 16);
            } else {
                codePoint = std::strtoul(otherTextValue.c_str() + 1, nullptr, 10);
            }
        }
        if (!codePoint || codePoint > 0x10ffff || (codePoint >= 0xd800 && codePoint <= 0xdfff)) {
            output.append(textValue.substr(index, end - index + 1));
        } else {
            if (codePoint < 128) {
                output.push_back(char(codePoint));
            } else if (codePoint < 2048) {
                output.push_back(char(0xc0 | (codePoint >> 6)));
                output.push_back(char(0x80 | (codePoint & 63)));
            } else if (codePoint < 65536) {
                output.push_back(char(0xe0 | (codePoint >> 12)));
                output.push_back(char(0x80 | ((codePoint >> 6) & 63)));
                output.push_back(char(0x80 | (codePoint & 63)));
            } else {
                output.push_back(char(0xf0 | (codePoint >> 18)));
                output.push_back(char(0x80 | ((codePoint >> 12) & 63)));
                output.push_back(char(0x80 | ((codePoint >> 6) & 63)));
                output.push_back(char(0x80 | (codePoint & 63)));
            }
        }
        index = end;
    }
    return output;
}

inline Text attr(const Text& tag, const Text& wanted) {
    size_t cursor = tag.find_first_of(" \t\r\n");
    if (cursor == Text::npos) {
        return {};
    }
    while (cursor < tag.size()) {
        while (cursor < tag.size() && std::isspace((unsigned char)tag[cursor])) {
            cursor = cursor + 1;
        }
        size_t attributeStart = cursor;
        while (cursor < tag.size() && !std::isspace((unsigned char)tag[cursor]) &&
               tag[cursor] != '=' && tag[cursor] != '>') {
            cursor = cursor + 1;
        }
        Text name = lower(tag.substr(attributeStart, cursor - attributeStart));
        while (cursor < tag.size() && std::isspace((unsigned char)tag[cursor])) {
            cursor = cursor + 1;
        }
        Text value;
        if (cursor < tag.size() && tag[cursor] == '=') {
            cursor = cursor + 1;
            while (cursor < tag.size() && std::isspace((unsigned char)tag[cursor])) {
                cursor = cursor + 1;
            }
            char quoteCharacter;
            if (cursor < tag.size() && (tag[cursor] == '\'' || tag[cursor] == '"')) {
                quoteCharacter = tag[cursor];
                cursor = cursor + 1;

            } else {
                quoteCharacter = 0;
            }
            attributeStart = cursor;
            while (cursor < tag.size()) {
                if (quoteCharacter) {
                    if (tag[cursor] == quoteCharacter) {
                        break;
                    }
                } else {
                    if (std::isspace((unsigned char)tag[cursor]) || tag[cursor] == '>') {
                        break;
                    }
                }
                cursor = cursor + 1;
            }
            value = tag.substr(attributeStart, cursor - attributeStart);
            if (quoteCharacter && cursor < tag.size()) {
                cursor = cursor + 1;
            }
        }
        if (name == wanted) {
            return entities(value);
        }
        if (attributeStart == cursor && cursor < tag.size()) {
            cursor = cursor + 1;
        }
    }
    return {};
}

struct Row {
    Text text;
    Text link;
    int field = -1;
    int form = -1;
    bool heading = false;
};

struct Field {
    Text name;
    Text value;
    Text type;
    int form = -1;
};

struct Form {
    Text action;
    Text method;
};

struct Document {
    List<Row> rows;
    List<Field> fields;
    List<Form> forms;
    Text title;
    bool truncated = false;

    void add(Text text, Text link = {}, int field = -1, int form = -1, bool heading = false) {
        if (rows.size() >= 1600) {
            truncated = true;
            return;
        }
        rows.push_back({text, link, field, form, heading});
    }

    void wrapped(Text text, const Text& link = {}, bool heading = false) {
        text = entities(text);
        Text line;
        for (size_t index = 0; index < text.size();) {
            unsigned char character = text[index];
            if (std::isspace(character)) {
                if (!line.empty() && line.back() != ' ') {
                    line.push_back(' ');
                }
                index = index + 1;
            } else {
                size_t byteCount;
                if (character < 128) {
                    byteCount = 1;
                } else if (character < 224) {
                    byteCount = 2;
                } else if (character < 240) {
                    byteCount = 3;
                } else {
                    byteCount = 4;
                }
                if (index + byteCount > text.size()) {
                    byteCount = 1;
                }
                line.append(text.substr(index, byteCount));
                index = index + byteCount;
            }
            if (line.size() >= 32) {
                size_t cut = line.rfind(' ');
                if (cut == Text::npos || cut < 14) {
                    cut = line.size();
                }
                add(trim(line.substr(0, cut)), link, -1, -1, heading);
                line = trim(line.substr(cut));
            }
        }
        if (!trim(line).empty()) {
            add(trim(line), link, -1, -1, heading);
        }
    }

    void finishLimit() {
        if (truncated && !rows.empty()) {
            rows.back() = {"[Page limit reached]", {}, -1, -1, false};
        }
    }

    void parse(const char* input, size_t length, const Text& url) {
        rows.clear();
        fields.clear();
        forms.clear();
        title.clear();
        truncated = false;
        Text html(input, std::min(length, size_t(262144)));
        Text link;
        Text skip;
        int form = -1;
        bool heading = false;
        bool inTitle = false;
        size_t cursor = 0;
        while (cursor < html.size() && !truncated) {
            if (html[cursor] != '<') {
                size_t end = html.find('<', cursor);
                size_t contentLength;
                if (end == Text::npos) {
                    contentLength = end;
                } else {
                    contentLength = end - cursor;
                }
                Text textValue = html.substr(cursor, contentLength);
                if (skip.empty()) {
                    if (inTitle) {
                        title.append(entities(textValue));
                    } else {
                        wrapped(textValue, link, heading);
                    }
                }
                if (end == Text::npos) {
                    break;
                }
                cursor = end;
                continue;
            }
            if (html.compare(cursor, 4, "<!--") == 0) {
                size_t commentEnd = html.find("-->", cursor + 4);
                if (commentEnd == Text::npos) {
                    break;
                }
                cursor = commentEnd + 3;
                continue;
            }
            size_t end = cursor + 1;
            char quote = 0;
            for (; end < html.size(); end = end + 1) {
                char character = html[end];
                if (quote) {
                    if (character == quote) {
                        quote = 0;
                    }
                } else if (character == '\'' || character == '"') {
                    quote = character;
                } else if (character == '>') {
                    break;
                }
            }
            if (end >= html.size()) {
                break;
            }
            Text tag = html.substr(cursor + 1, end - cursor - 1);
            cursor = end + 1;
            bool closing = !tag.empty() && tag[0] == '/';
            if (closing) {
                tag.erase(0, 1);
            }
            Text name = lower(tag.substr(0, tag.find_first_of(" \t\r\n/")));
            if (!skip.empty()) {
                if (closing && name == skip) {
                    skip.clear();
                }
                continue;
            }
            if (name == "script" || name == "style" || name == "svg") {
                if (!closing) {
                    skip = name;
                }
                continue;
            }
            if (name == "title") {
                inTitle = !closing;
                continue;
            }
            if (inTitle) {
                continue;
            }
            if (name == "a") {
                if (closing) {
                    link = Text();
                } else {
                    link = resolve(url, attr(tag, "href"));
                }
                continue;
            }
            if (name.size() == 2 && name[0] == 'h' && name[1] >= '1' && name[1] <= '6') {
                heading = !closing;
                continue;
            }
            if (name == "form") {
                if (closing) {
                    form = -1;
                } else if (forms.size() < 32) {
                    form = int(forms.size());
                    Text action = attr(tag, "action");
                    forms.push_back({resolve(url, action), lower(attr(tag, "method"))});
                }
                continue;
            }
            if (!closing && name == "input" && form >= 0) {
                Text type = lower(attr(tag, "type"));
                if (type.empty()) {
                    type = "text";
                }
                if (type == "submit") {
                    if (attr(tag, "value").empty()) {
                        add("[Submit]", {}, -1, form);
                    } else {
                        add("[" + attr(tag, "value") + "]", {}, -1, form);
                    }
                    continue;
                }
                if (fields.size() < 64 &&
                    (type == "text" || type == "search" || type == "email" || type == "url" ||
                     type == "tel" || type == "password" || type == "hidden" || type == "number")) {
                    int index = int(fields.size());
                    fields.push_back({attr(tag, "name"), attr(tag, "value"), type, form});
                    if (type != "hidden") {
                        if (attr(tag, "placeholder").empty()) {
                            add("[" + fields.back().name + "]", {}, index);
                        } else {
                            add("[" + attr(tag, "placeholder") + "]", {}, index);
                        }
                    }
                }
                continue;
            }
            if (!closing && name == "button" && form >= 0) {
                add("[Submit]", {}, -1, form);
                continue;
            }
            if (!closing && name == "img") {
                Text alt = attr(tag, "alt");
                if (!alt.empty()) {
                    wrapped("[Image: " + alt + "]", link);
                }
                continue;
            }
            if (!closing && (name == "br" || name == "hr")) {
                add("");
            }
        }
        finishLimit();
        if (rows.empty()) {
            add("No readable HTML text. Try Assisted mode.");
        }
    }

    Text formData(int index) const {
        Text data;
        for (auto& field : fields) {
            if (field.form == index && !field.name.empty()) {
                if (!data.empty()) {
                    data.push_back('&');
                }
                data.append(encode(field.name) + "=" + encode(field.value));
            }
        }
        return data;
    }
};
} // namespace webdoc
