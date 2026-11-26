// Шифр сложной перестановки (перестановка символов в блоках + перестановка строк по ключевому слову) привет
#define NOMINMAX
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>
#include <stdexcept>
#include <cstdint>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#endif

using std::string;
using std::u32string;
using std::vector;

// ---------- UTF-8 <-> UTF-32 ----------
u32string utf8ToU32(const string& s) {
    u32string r;
    size_t i = 0;
    if (s.size() >= 3 && (uint8_t)s[0] == 0xEF && (uint8_t)s[1] == 0xBB && (uint8_t)s[2] == 0xBF)
        i = 3; // пропускаем BOM
    while (i < s.size()) {
        uint8_t c = (uint8_t)s[i];
        char32_t cp;
        size_t n;
        if (c < 0x80) { cp = c;        n = 0; }
        else if ((c >> 5) == 0x6) { cp = c & 0x1F; n = 1; }
        else if ((c >> 4) == 0xE) { cp = c & 0x0F; n = 2; }
        else if ((c >> 3) == 0x1E) { cp = c & 0x07; n = 3; }
        else throw std::runtime_error("Файл не в кодировке UTF-8 (сохраните его как UTF-8).");
        if (i + n >= s.size() + (n == 0 ? 1 : 0))
            throw std::runtime_error("Некорректная последовательность UTF-8.");
        for (size_t k = 1; k <= n; ++k) {
            uint8_t b = (uint8_t)s[i + k];
            if ((b >> 6) != 2) throw std::runtime_error("Некорректная последовательность UTF-8.");
            cp = (cp << 6) | (b & 0x3F);
        }
        r.push_back(cp);
        i += n + 1;
    }
    return r;
}

string u32ToUtf8(const u32string& s) {
    string r;
    for (char32_t cp : s) {
        if (cp < 0x80) r += (char)cp;
        else if (cp < 0x800) {
            r += (char)(0xC0 | (cp >> 6));
            r += (char)(0x80 | (cp & 0x3F));
        }
        else if (cp < 0x10000) {
            r += (char)(0xE0 | (cp >> 12));
            r += (char)(0x80 | ((cp >> 6) & 0x3F));
            r += (char)(0x80 | (cp & 0x3F));
        }
        else {
            r += (char)(0xF0 | (cp >> 18));
            r += (char)(0x80 | ((cp >> 12) & 0x3F));
            r += (char)(0x80 | ((cp >> 6) & 0x3F));
            r += (char)(0x80 | (cp & 0x3F));
        }
    }
    return r;
}

// ---------- Вспомогательные ----------
char32_t toUpper(char32_t c) {
    if (c >= U'a' && c <= U'z') return c - 32;
    if (c >= 0x430 && c <= 0x44F) return c - 32; // а-я
    if (c >= 0x450 && c <= 0x45F) return c - 80; // ё и др.
    return c;
}

// Вес буквы для алфавитной нумерации (Ё стоит сразу после Е)
uint32_t weight(char32_t c) {
    c = toUpper(c);
    if (c == 0x401) return 0x415 * 2 + 1;
    return (uint32_t)c * 2;
}

// Ключ 1: "2,4,5,1,3,6" -> {2,4,5,1,3,6}
vector<int> parseNumericKey(const string& s) {
    vector<int> key;
    string cur;
    for (size_t i = 0; i <= s.size(); ++i) {
        if (i == s.size() || s[i] == ',' || s[i] == ' ' || s[i] == ';') {
            if (!cur.empty()) {
                for (char ch : cur)
                    if (ch < '0' || ch > '9')
                        throw std::runtime_error("Ключ 1 должен содержать только числа через запятую.");
                key.push_back(std::stoi(cur));
                cur.clear();
            }
        }
        else cur += s[i];
    }
    if (key.empty()) throw std::runtime_error("Ключ 1 пуст.");
    vector<int> chk = key;
    std::sort(chk.begin(), chk.end());
    for (size_t i = 0; i < chk.size(); ++i)
        if (chk[i] != (int)i + 1)
            throw std::runtime_error("Ключ 1 должен быть перестановкой чисел от 1 до n без повторов.");
    return key;
}

// Ключ 2: индексы букв слова в порядке их алфавитной нумерации
vector<int> keywordOrder(const u32string& word) {
    vector<int> idx(word.size());
    for (size_t i = 0; i < idx.size(); ++i) idx[i] = (int)i;
    std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) {
        return weight(word[a]) < weight(word[b]);
        });
    return idx; // idx[k] = позиция буквы, получившей номер k+1
}

// ---------- Шаг 1: перестановка символов внутри блоков ----------
u32string blockPermute(const u32string& t, const vector<int>& key, bool enc) {
    size_t n = key.size();
    u32string out(t.size(), U' ');
    for (size_t b = 0; b + n <= t.size(); b += n)
        for (size_t j = 0; j < n; ++j) {
            size_t src = key[j] - 1;
            if (enc) out[b + j] = t[b + src];
            else     out[b + src] = t[b + j];
        }
    return out;
}

// ---------- Шаг 2: перестановка строк по ключевому слову ----------
u32string rowPermute(const u32string& t, size_t n, const vector<int>& byRank, bool enc) {
    size_t m = byRank.size();
    size_t rows = t.size() / n;
    u32string out(t.size(), U' ');
    for (size_t g = 0; g < rows; g += m) {
        size_t gs = std::min(m, rows - g);
        vector<int> order;
        for (int idx : byRank)
            if ((size_t)idx < gs) order.push_back(idx);
        for (size_t pos = 0; pos < gs; ++pos) {
            size_t srcRow = g + order[pos];
            size_t dstRow = g + pos;
            for (size_t c = 0; c < n; ++c) {
                if (enc) out[dstRow * n + c] = t[srcRow * n + c];
                else     out[srcRow * n + c] = t[dstRow * n + c];
            }
        }
    }
    return out;
}

// ---------- Шифрование / дешифрование ----------
u32string encrypt(u32string text, const vector<int>& key1, const u32string& key2, char32_t pad) {
    size_t n = key1.size();
    while (text.size() % n != 0) text.push_back(pad);
    text = blockPermute(text, key1, true);
    return rowPermute(text, n, keywordOrder(key2), true);
}

u32string decrypt(u32string text, const vector<int>& key1, const u32string& key2) {
    size_t n = key1.size();
    if (text.size() % n != 0)
        throw std::runtime_error("Длина шифртекста не кратна длине ключа 1 — текст повреждён или ключи неверны.");
    text = rowPermute(text, n, keywordOrder(key2), false);
    return blockPermute(text, key1, false);
}

// ---------- Файлы ----------
string readFile(const string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("Не удалось открыть входной файл: " + path);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

void writeFile(const string& path, const string& data) {
    std::ofstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("Не удалось создать выходной файл: " + path);
    f << data;
}

// ---------- Справка ----------
void printHelp() {
    std::cout <<
        R"(Шифр сложной перестановки (перестановка символов в блоках + перестановка строк)

ИСПОЛЬЗОВАНИЕ:
  cipher -e|-d -i <входной_файл> -o <выходной_файл> -k1 <ключ1> -k2 <ключ2> [-p <символ>]
  cipher -h | --help

ПАРАМЕТРЫ:
  -e            зашифровать текст
  -d            расшифровать текст
  -i <файл>     полное имя входного текстового файла (UTF-8)
  -o <файл>     имя выходного файла, в который будет записан результат
  -k1 <ключ>    числовой ключ: перестановка чисел 1..n через запятую,
                определяет порядок символов внутри блока длиной n.
                Пример: 2,4,5,1,3,6
  -k2 <слово>   ключевое слово: определяет порядок строк (блоков);
                буквы нумеруются по алфавиту. Пример: КОРЕНЬ
  -p <символ>   символ-заполнитель для неполного последнего блока
                (по умолчанию X). Используется только при шифровании.
  -h, --help    показать эту справку

ПРИМЕРЫ:
  cipher -e -i C:\data\input.txt -o C:\data\enc.txt -k1 2,4,5,1,3,6 -k2 КОРЕНЬ
  cipher -d -i C:\data\enc.txt -o C:\data\dec.txt -k1 2,4,5,1,3,6 -k2 КОРЕНЬ

ПРИМЕЧАНИЯ:
  * При дешифровании ключи должны совпадать с ключами шифрования.
  * Если текст длиннее, чем число строк, ключевое слово повторяется по вертикали.
  * Символ-заполнитель, добавленный при шифровании, остаётся в конце расшифрованного текста.
)" << std::endl;
}

// ---------- Аргументы командной строки (в UTF-8 на любой ОС) ----------
vector<string> getArgs(int argc, char** argv) {
#ifdef _WIN32
    (void)argc; (void)argv;
    int wc = 0;
    LPWSTR* w = CommandLineToArgvW(GetCommandLineW(), &wc);
    vector<string> args;
    for (int i = 0; i < wc; ++i) {
        int len = WideCharToMultiByte(CP_UTF8, 0, w[i], -1, nullptr, 0, nullptr, nullptr);
        string s(len > 0 ? len - 1 : 0, '\0');
        if (len > 1) WideCharToMultiByte(CP_UTF8, 0, w[i], -1, &s[0], len, nullptr, nullptr);
        args.push_back(s);
    }
    LocalFree(w);
    return args;
#else
    return vector<string>(argv, argv + argc);
#endif
}

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    try {
        vector<string> args = getArgs(argc, argv);
        if (args.size() < 2) { printHelp(); return 0; }

        char mode = 0;
        string in, out, k1, k2, pad = "X";

        for (size_t i = 1; i < args.size(); ++i) {
            const string& a = args[i];
            auto next = [&](const string& name) -> string {
                if (i + 1 >= args.size())
                    throw std::runtime_error("После параметра " + name + " ожидается значение.");
                return args[++i];
                };
            if (a == "-h" || a == "--help" || a == "/?") { printHelp(); return 0; }
            else if (a == "-e") mode = 'e';
            else if (a == "-d") mode = 'd';
            else if (a == "-i") in = next(a);
            else if (a == "-o") out = next(a);
            else if (a == "-k1") k1 = next(a);
            else if (a == "-k2") k2 = next(a);
            else if (a == "-p") pad = next(a);
            else throw std::runtime_error("Неизвестный параметр: " + a + " (см. справку: cipher -h)");
        }

        if (!mode) throw std::runtime_error("Не указан режим: -e (шифрование) или -d (дешифрование).");
        if (in.empty() || out.empty() || k1.empty() || k2.empty())
            throw std::runtime_error("Необходимо указать -i, -o, -k1 и -k2 (см. справку: cipher -h).");

        vector<int> key1 = parseNumericKey(k1);
        u32string key2 = utf8ToU32(k2);
        if (key2.empty()) throw std::runtime_error("Ключевое слово пусто.");
        u32string padU = utf8ToU32(pad);
        if (padU.size() != 1) throw std::runtime_error("Символ-заполнитель должен быть ровно одним символом.");

        u32string text = utf8ToU32(readFile(in));
        // переводы строк в тексте не обрабатываем как данные
        text.erase(std::remove_if(text.begin(), text.end(),
            [](char32_t c) { return c == U'\r' || c == U'\n'; }), text.end());

        u32string result = (mode == 'e') ? encrypt(text, key1, key2, padU[0])
            : decrypt(text, key1, key2);
        writeFile(out, u32ToUtf8(result));
        std::cout << (mode == 'e' ? "Текст зашифрован" : "Текст расшифрован")
            << ". Результат записан в файл: " << out << std::endl;
    }
    catch (const std::exception& e) {
        std::cerr << "Ошибка: " << e.what() << std::endl;
        return 1;
    }
    return 0;
}