#pragma once

#include <stdint.h>
#include <string.h>

// PubSubClient передаёт тело PUBLISH по байту. Собираем только скалярные
// поля объекта print. Вложенные массивы AMS могут занимать десятки килобайт.
// Окончательное преобразование значений и экранированных строк делает ArduinoJson.
class BambuReport {
public:
    void reset() {
        used = 0;
        depth = 0;
        state = Start;
        inPrint = found = capture = escaped = false;
        append('{');
    }

    bool complete() const { return state == Done; }
    bool hasPrint() const { return found; }
    char* data() { return output; }

    void push(char c) {
        if (state == Failed) return;
        if (state == KeyString || state == ValueString) {
            if (static_cast<uint8_t>(c) < 32) return fail();
            if (state == ValueString && capture) append(c);
            if (state == Failed) return;
            if (!escaped && c == '"') {
                if (state == KeyString) {
                    key[keyLength] = 0;
                    state = Colon;
                } else state = Separator;
                return;
            }
            if (state == KeyString && keyLength < sizeof(key)-1) key[keyLength++] = c;
            escaped = !escaped && c == '\\';
            return;
        }
        const bool space = c == ' ' || c == '\n' || c == '\r' || c == '\t';
        if (state == Literal) {
            if (!space && c != ',' && c != '}' && c != ']') {
                if (capture) append(c);
                return;
            }
            state = Separator;
        }
        if (space) return;
        switch (state) {
            case Start:
                if (c != '{') return fail();
                open(c);
                break;
            case FirstKey:
                if (c == '}') return close(c);
                [[fallthrough]];
            case Key:
                if (c != '"') return fail();
                keyLength = 0;
                state = KeyString;
                break;
            case Colon:
                if (c != ':') return fail();
                state = Value;
                break;
            case FirstItem:
                if (c == ']') return close(c);
                [[fallthrough]];
            case Value:
                if (c == '{' || c == '[') {
                    if (depth == 1 && !strcmp(key,"print") && c == '{') {
                        if (found) return fail();
                        inPrint = found = true;
                    }
                    return open(c);
                }
                if (c != '"' && c != '-' && (c < '0' || c > '9') &&
                    c != 't' && c != 'f' && c != 'n') return fail();
                capture = depth == 2 && inPrint && wanted(key);
                state = c == '"' ? ValueString : Literal;
                if (capture) {
                    if (used > 1) append(',');
                    append('"');
                    for (const char* p = key; *p; ++p) append(*p);
                    append('"');
                    append(':');
                    append(c);
                }
                break;
            case Separator:
                if (c != ',') return close(c);
                state = closing[depth-1] == '}' ? Key : Value;
                break;
            default: fail();
        }
    }

private:
    enum State : uint8_t { Start, FirstKey, Key, KeyString, Colon, FirstItem, Value,
                           ValueString, Literal, Separator, Done, Failed };
    char output[1024], key[32], closing[24];
    uint16_t used;
    uint8_t depth, keyLength;
    bool inPrint, found, capture, escaped;
    State state = Failed;

    static bool wanted(const char* name) {
        static const char* const fields[] = {
            "gcode_state", "mc_percent", "mc_remaining_time", "nozzle_temper",
            "nozzle_target_temper", "bed_temper", "bed_target_temper", "layer_num",
            "total_layer_num", "subtask_name", "cooling_fan_speed", "big_fan1_speed"
        };
        for (auto field : fields) if (!strcmp(name,field)) return true;
        return false;
    }
    void fail() { state = Failed; }
    void append(char c) {
        if (used == sizeof(output)) return fail();
        output[used++] = c;
    }
    void open(char c) {
        if (depth == sizeof(closing)) return fail();
        closing[depth++] = c == '{' ? '}' : ']';
        state = c == '{' ? FirstKey : FirstItem;
    }
    void close(char c) {
        if (!depth || closing[depth-1] != c) return fail();
        if (depth == 2) inPrint = false;
        state = --depth ? Separator : Done;
        if (state == Done) {
            append('}');
            append(0);
        }
    }
};
