#include <Python.h>
#include <iostream>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <windows.h>
#include <conio.h>
#include <iomanip>
#include <sstream>

using namespace std;
namespace fs = std::filesystem;

struct Verb
{
    string word;
    string stressed_word;
    string ending;
    vector<int> sentence_indexes;
};

vector<Verb> verbs;
map<string, vector<size_t>> rhyme_groups;
bool is_running = true;

enum class ACTIONS : int
{
    NO_ACTION,
    MOVE_UP,
    MOVE_DOWN,
    EXIT,
    ENTER,
    BACK,
};


string strip_accent(string s) // Убираем символ ударения U+0301 (байты CC 81), чтобы в отчёте было "читать", а не "чита́ть"
{
    const string accent = "\u0301";
    size_t pos;
    while ((pos = s.find(accent)) != string::npos)
        s.erase(pos, accent.size());
    return s;
}

// Ключ для сортировки по русскому алфавиту (е < ё < ж).
// Исходное слово при этом не меняется.
string alphabetical_key(const string& word)
{
    string key;
    for (size_t i = 0; i < word.size(); ++i)
    {
        if (word.compare(i, 2, "е") == 0)
        {
            key += "е0";
            ++i;
        }
        else if (word.compare(i, 2, "ё") == 0)
        {
            key += "е1";
            ++i;
        }
        else
            key += word[i];
    }
    return key;
}

string current_datetime() //получение строки даты и времени
{
    auto now = chrono::system_clock::now();
    auto t = chrono::system_clock::to_time_t(now);
    tm tm_now{};
    localtime_s(&tm_now, &t);
    ostringstream oss;
    oss << put_time(&tm_now, "%Y-%m-%d %H:%M:%S");
    return oss.str();
}

// Общее число рифмующихся пар: для группы из n глаголов
size_t count_rhyme_pairs()
{
    size_t total = 0;
    for (const auto& [ending, group] : rhyme_groups)
        if (group.size() > 1)
            total += group.size() * (group.size() - 1) / 2;
    return total;
}

size_t count_verbs()
{
    size_t total = 0;
    for (const auto& [ending, group] : rhyme_groups)
        if (group.size() > 1)
            total += group.size();
    return total;
}

void write_report_header(ofstream& fos, const string& title, const string& input_name, string info)
{
    fos << "===== " << title << " =====\n"
        << "Дата/время обработки: " << current_datetime() << '\n'
        << "Входной файл: " << input_name << '\n'
        << info << '\n'
        << "===============================================\n\n";
}


// Поиск начала гласной буквы, на которой стоит ударение \u0301
int accent_index(const string& str) {
    size_t pos = str.find("\u0301");
    if (pos == string::npos || pos == 0) return -1;

    size_t i = pos - 1;
    // Пропускаем хвостовые байты UTF-8 (10xxxxxx), чтобы встать на заголовочный байт буквы
    while (i > 0 && (static_cast<unsigned char>(str[i]) & 0xC0) == 0x80) {
        --i;
    }
    return static_cast<int>(i);
}

string get_ending(const string& str) {
    int idx = accent_index(str);
    if (idx < 0) return "";
    return str.substr(idx);
}

void search_rhyme()
{
    rhyme_groups.clear();

    // Сортируем глаголы до построения групп, чтобы индексы оставались корректными.
    sort(verbs.begin(), verbs.end(),
        [](const Verb& a, const Verb& b)
        {
            string first = alphabetical_key(a.word);
            string second = alphabetical_key(b.word);

            if (first == second)
                return a.stressed_word < b.stressed_word;

            return first < second;
        });

    for (size_t i = 0; i < verbs.size(); ++i)
    {
        if (!verbs[i].ending.empty())
            rhyme_groups[verbs[i].ending].push_back(i);
    }
}

string generateFileName()
{
    auto now = chrono::system_clock::now();
    auto time_t_now = chrono::system_clock::to_time_t(now);
    tm tm_now{};
    localtime_s(&tm_now, &time_t_now);
    
    return to_string(tm_now.tm_hour) + "_" + 
           to_string(tm_now.tm_min) + "_" + 
           to_string(tm_now.tm_sec) + ".txt";
}

fs::path get_dir(const string& mode, const string&  base_name) {
    fs::path words = mode;
    error_code ec;
    fs::create_directories(words, ec);

    if (ec) {
        cout << "Критическая ошибка создания директории " << words.string()
             << ": " << ec.message() << " (Код: " << ec.value() << ")\n";
        return fs::path();
    }
    string file_name = base_name + "_" + mode + "_" +  generateFileName();
    return words / file_name; // вместо fs::u8path
}

void save_verbs(const string& base_name, const string& input_name)
{
    fs::path filePath = get_dir("all_verbs", base_name);
    if (filePath.empty()) {
        cout << "Сохранение отменено: не удалось перенаправить путь.\n";
        return;
    }
    ofstream fos(filePath, ios::out | ios::trunc);

    string info = "Количество найденных глаголов: " + to_string(count_verbs());
    write_report_header(fos, "Отчёт о глаголах образующих рифмованную пару", input_name, info);

    int ind = 1;
    for (const auto& verb : verbs)
    {
        auto group = rhyme_groups.find(verb.ending);
        if (group == rhyme_groups.end() || group->second.size() < 2)
            continue; // глагол без рифмы в отчёт не попадает

        const vector<int>& sentences = verb.sentence_indexes;

        fos << ind++ << ") " << verb.word << '\n';
        fos << "  Число появлений в тексте: " << sentences.size() << '\n';
        fos << "  Число уникальных пар с этим словом: " << group->second.size() - 1 << '\n';
        fos << "  Номера предложений с этим словом: ";
        for (size_t i = 0; i < sentences.size(); ++i)
        {
            if (i) fos << ", ";
            fos << sentences[i];
        }
        fos << "\n\n";
    }
    fos.close();
    cout << "Статистика по глаголам, образующим рифмы, сохранена в файл: "
         << fs::absolute(filePath).string() << '\n';
}

void write_rhyme_pair(ofstream& fos, int& ind, const Verb& first, const Verb& second)
{
    fos << ind++ << ") " << first.word << " - " << second.word << '\n';
    fos << "Число появлений\tслова \"" << first.word << "\" - "
        << first.sentence_indexes.size() << '\n';
    fos << "Число появлений\tслова \"" << second.word << "\" - "
        << second.sentence_indexes.size() << "\n\n";
}

void save_rhymes(const string& base_name, const string& input_name)
{
    fs::path filePath = get_dir("unic_rhymes", base_name);
    if (filePath.empty()) {
        cout << "Сохранение отменено: не удалось перенаправить путь.\n";
        return;
    }
    ofstream fos(filePath, ios::out | ios::trunc);

    string info = "Общее количество найденных рифмующихся пар: " + to_string(count_rhyme_pairs());
    write_report_header(fos, "Отчёт о поиске однородных рифм", input_name, info);

    int ind = 1;

    for (size_t i = 0; i < verbs.size();)
    {
        size_t end = i + 1;
        while (end < verbs.size() && verbs[end].word == verbs[i].word)
            ++end;

        if (end == i + 1)
        {
            auto group = rhyme_groups.find(verbs[i].ending);
            if (group != rhyme_groups.end())
            {
                // В группе индексы уже отсортированы; берём только последующие глаголы.
                auto first = upper_bound(group->second.begin(), group->second.end(), i);
                for (auto it = first; it != group->second.end(); ++it)
                    write_rhyme_pair(fos, ind, verbs[i], verbs[*it]);
            }
        }
        else
        {
            // Если несколько глаголов пишутся одинаково, но имеют разные ударения,
            // выводим пары по второму слову, не объединяя разные ударные формы.
            for (size_t j = i + 1; j < verbs.size(); ++j)
            {
                for (size_t k = i; k < end && k < j; ++k)
                {
                    if (!verbs[k].ending.empty() && verbs[k].ending == verbs[j].ending)
                        write_rhyme_pair(fos, ind, verbs[k], verbs[j]);
                }
            }
        }
        i = end;
    }
    fos.close();

    cout << "Рифмующиеся глаголы сохранены в файл: " << fs::absolute(filePath).string() << '\n';
}

ACTIONS getPressedKey()
{
    unsigned int key = _getch();

    switch (key)
    {
    case 0x0D:
        return ACTIONS::ENTER;

    case 0x08:
        return ACTIONS::BACK;
        
    case 0x1B:
        return ACTIONS::EXIT;

    case 0xE0:
        {
            if (!_kbhit())
                return ACTIONS::NO_ACTION;

            key = _getch();

            if (key == 0x48)
                return ACTIONS::MOVE_UP;
            else if (key == 0x50)
                return ACTIONS::MOVE_DOWN;
        }

    default:
        return ACTIONS::NO_ACTION;
    }
}

void draw_menu(int index, const vector<string>& page_choice) {
    for (size_t i = 0; i < page_choice.size(); ++i) {
        if (static_cast<int>(i) == index)
            cout << "> " << page_choice[i] << "\n";
        else
            cout << "  " << page_choice[i] << "\n";
    }
}

bool is_valid_data_file(const fs::path& file_path)
{
    ifstream fin(file_path);
    if (!fin.is_open()) return false;
    fin.close();
    return true;
}

vector<string> collect_valid_files()
{
    error_code ec;
    vector<string> files;
    fs::path input_dir = "input";

    for (const auto& entry : fs::directory_iterator(input_dir, ec)) {
        if (entry.is_regular_file(ec) && entry.path().extension() == ".txt") {
            if (is_valid_data_file(entry.path())) {
                // Заменяем u8string() на string()
                files.push_back(entry.path().filename().string());
            }
        }
    }
    return files;
}

string choose_data_file_menu()
{
    fs::path input_dir = "input";
    error_code ec;

    // Проверка директории app/input на существование
    if (!fs::exists(input_dir, ec) || !fs::is_directory(input_dir, ec))
    {
        system("cls");
        cout << "Не найдено директории app\\input. Cоздайте директорию и добавьте в нее входные файлы.";
        getPressedKey();
        return "";
    }
    vector<string> files = collect_valid_files();

    // Проверка, что в директории app/input есть текстовые файлы для анализа
    if (files.empty()) {
        system("cls");
        cout << "В папке input подходящих файлов не найдено.\nДобавьте файлы в директорию app\\input и перезапустите программу.";
        getPressedKey();
        return "";
    }

    int index = 0;
    int count = static_cast<int>(files.size());
    ACTIONS action;
    string message = "Выберите файл для анализа. Для перемещения курсора по пунктам меню используйте клавиши стрелок вверх и вниз.\n"
                     "Для выбора файла нажмите клавишу Enter, для завершения работы с программой нажмите клавишу ESC.";

    // Меню выбора входного файла
    do
    {
        system("cls");
        cout << message << "\n\n";
        draw_menu(index, files);

        action = getPressedKey();

        if (action == ACTIONS::MOVE_UP)
        {
            index = (index - 1 + count) % count;
        }
        else if (action == ACTIONS::MOVE_DOWN)
        {
            index = (index + 1) % count;
        }
        else if (action == ACTIONS::EXIT)
        {
            is_running = false;
            return "";
        }

    } while (action != ACTIONS::ENTER);

    return files[index];
}

string extract_verbs(const string& input_file)
{
    if (input_file.empty()) return "";

    verbs.clear();

    PyObject* pModule = PyImport_ImportModule("verb_analiser");
    if (!pModule) {
        PyErr_Print();
        cerr << "Не удалось загрузить модуль verb_analiser" << endl;
        return "";
    }

    PyObject* pFunc = PyObject_GetAttrString(pModule, "analyze");
    if (!pFunc || !PyCallable_Check(pFunc)) {
        Py_XDECREF(pFunc);
        Py_XDECREF(pModule);
        cerr << "Функция analyze не найдена" << endl;
        return "";
    }

    PyObject* pArgs = PyTuple_New(1);
    // Передаем путь в Python как полноценный UTF-8
    PyObject* pValue = PyUnicode_FromString(input_file.c_str());
    if (!pArgs || !pValue) {
        PyErr_Print();
        Py_XDECREF(pValue);
        Py_XDECREF(pArgs);
        Py_DECREF(pFunc);
        Py_DECREF(pModule);
        return "";
    }
    PyTuple_SetItem(pArgs, 0, pValue);

    PyObject* pResult = PyObject_CallObject(pFunc, pArgs);

    string output_file;

    // analyze возвращает кортеж: (словарь глаголов, путь к созданному файлу)
    if (pResult && PyTuple_Check(pResult) && PyTuple_Size(pResult) == 2) {
        PyObject* pVerbs = PyTuple_GetItem(pResult, 0);
        PyObject* pOutputFile = PyTuple_GetItem(pResult, 1);

        if (PyDict_Check(pVerbs) && PyUnicode_Check(pOutputFile)) {
            const char* path_utf8 = PyUnicode_AsUTF8(pOutputFile);
            if (path_utf8)
                output_file = path_utf8;
            else
                PyErr_Print();

            PyObject *key = nullptr;
            PyObject *value = nullptr;
            Py_ssize_t pos = 0;

            while (PyDict_Next(pVerbs, &pos, &key, &value)) {
                const char* verb_utf8 = PyUnicode_AsUTF8(key);

                if (verb_utf8 && PyList_Check(value)) {
                    Py_ssize_t list_size = PyList_Size(value);
                    vector<int> sentence_indices;
                    sentence_indices.reserve(list_size);

                    for (Py_ssize_t j = 0; j < list_size; ++j) {
                        PyObject* item = PyList_GetItem(value, j);
                        if (PyLong_Check(item)) {
                            sentence_indices.push_back(static_cast<int>(PyLong_AsLong(item)));
                        }
                    }

                    Verb verb;
                    verb.stressed_word = verb_utf8;
                    verb.word = strip_accent(verb.stressed_word);
                    verb.ending = get_ending(verb.stressed_word);
                    verb.sentence_indexes = move(sentence_indices);

                    verbs.push_back(move(verb));
                }
            }
        } else {
            cerr << "Функция analyze вернула данные неверного формата." << endl;
        }
    } else if (!pResult) {
        PyErr_Print();
    } else {
        cerr << "Функция analyze вернула данные неверного формата." << endl;
    }

    Py_XDECREF(pResult);
    Py_XDECREF(pArgs);
    Py_XDECREF(pFunc);
    Py_XDECREF(pModule);

    return output_file;
}

int main() {

    Py_Initialize();

    // Включаем UTF-8 для консоли Windows
    setlocale(LC_ALL, ".UTF-8");
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    cout << "Здравствуйте!\nДанная программа предназначена для поиска рифмующихся пар глаголов.\n"
         << "Для завершения работы с программой нажмите клавишу ESC, а для продолжения - любую другую клавишу.\n";

    if (getPressedKey() == ACTIONS::EXIT)
    {
        is_running = false;
    }

    while (is_running)
    {
        verbs.clear();
        rhyme_groups.clear();
        string chosen_file = choose_data_file_menu();

        if (is_running && !chosen_file.empty())
        {
            system("cls");
            cout << "Выполняется анализ...\n";


            fs::path relative_file_path = fs::path("input") / chosen_file;
            string edited_file = extract_verbs(relative_file_path.string());
            system("cls");

            if (edited_file.empty())
            {
                cout << "Не удалось выполнить анализ файла.\n";
            }
            else
            {

                if (verbs.empty())
                {
                    cout << "Глаголов в файле не обнаружено.\n";
                }
                else
                {
                    cout << "Глаголы из анализируемого файла загружены.\n";
                    search_rhyme();
                    // Получаем имя файла без расширения (например, "стих" из "стих.txt")
                    string base_input_name = fs::path(chosen_file).stem().string();

                    cout << "Анализ проведён.\n";
                    cout << "Разбитый по предложениям текст сохранён в файл: " << edited_file << '\n';
                    save_rhymes(base_input_name, chosen_file);
                    save_verbs(base_input_name, chosen_file);
                }
            }

            cout << "\nДля завершения работы с программой нажмите клавишу ESC, для продолжения - любую другую клавишу: ";
            if (getPressedKey() == ACTIONS::EXIT)
            {
                is_running = false;
            }
        }
        else
        {
            is_running = false;
        }
    }

    Py_Finalize();
    return 0;
}