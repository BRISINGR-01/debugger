#ifdef __DBG_IMPL

#include <string>

inline const std::string __dbg_bool(const bool v);
inline const std::string __dbg_char(const char v);
inline const std::string __dbg_short(const short v);
inline const std::string __dbg_int(const int v);
inline const std::string __dbg_long(const long v);
inline const std::string __dbg_long_long(const long long v);
inline const std::string __dbg_float(const float v);
inline const std::string __dbg_double(const double v);
inline const std::string __dbg_long_double(const long double v);
inline const std::string __dbg_cstr(const char *v);

#ifdef __cplusplus
#include <sstream>
#include <vector>
template <typename T>
inline const std::string __dbg_vector(const std::vector<T> &v, __dbg_printer_t printer);
#include <map>
template <typename K, typename V>
inline const std::string __dbg_map(const std::map<K, V> &m, __dbg_printer_t printerKey, __dbg_printer_t printerVal);
inline const std::string __dbg_addr(const void *v);
#endif

struct __dbg_Var;
static std::string __dbg_gen_id(std::string file, int line);
inline void __func_enter(const std::string ctx, const std::string func_name, const struct __dbg_Var args[], int args_count);
inline void __func_exit(const std::string ctx);
inline void __func_return(const std::string ctx, std::string type, std::string returnVal);
inline void __var_decl(const std::string ctx, std::string name, std::string type, std::string val);
inline void __var_change(const std::string ctx, std::string name, std::string type, std::string val, std::string oldVal);
inline void __expr(const std::string ctx, std::string type, std::string val);

#else
#define __DBG_IMPL

#include <string>
#include <sys/time.h>

// ==== Serializers =================================

inline const std::string __dbg_bool(const bool v) { return v ? "true" : "false"; }
inline const std::string __dbg_char(const char v) { return std::to_string(v); }
inline const std::string __dbg_short(const short v) { return std::to_string(v); }
inline const std::string __dbg_int(const int v) { return std::to_string(v); }
inline const std::string __dbg_long(const long v) { return std::to_string(v); }
inline const std::string __dbg_long_long(const long long v) { return std::to_string(v); }
inline const std::string __dbg_float(const float v) { return std::to_string(v); }
inline const std::string __dbg_double(const double v) { return std::to_string(v); }
inline const std::string __dbg_long_double(const long double v) { return std::to_string(v); }
inline const std::string __dbg_cstr(const char *v) { return '"' + std::string(v) + '"'; }
inline const std::string __dbg_null(void) { return "null"; }
inline const std::string __dbg_unsupported(void) { return "\"<unsupported>\""; }
inline const std::string __dbg_unsupported_type(const std::string t) { return "\"<" + t + ">\""; }

#ifdef __cplusplus

inline const std::string __dbg_basic_string(const std::string str) { return str; }

/* signature every generated per-element wrapper must match */
typedef std::string (*__dbg_printer_t)(const void *elem);

template <typename T>
using __dbg_printer_T = std::string (*)(const T &elem);

// fixed-size arrays: every element is already expanded at the call site
template <typename... Parts>
inline std::string __dbg_arr(std::size_t total, std::size_t shown, Parts &&...parts)
{
    std::string out = "[";
    bool first = true;
    auto add = [&](const std::string &p)
    {
        if (!first)
            out += ", ";
        first = false;
        out += p;
    };
    (add(std::string(std::forward<Parts>(parts))), ...); // no-op for an empty pack

    if (total > shown)
        out += first ? "..." : ", ...";
    return out + "]";
}

#include <cstdint>
#include <sstream>
#include <vector>
template <typename T>
inline const std::string __dbg_vector(const std::vector<T> &v, __dbg_printer_T<T> printer)
{
    if (v.empty())
        return "[]";

    std::string out{'['};

    for (const auto &el : v)
        out += printer(el) + ", ";

    out[out.size() - 1] = ']';

    return out;
}
#include <map>
template <typename K, typename V>
inline const std::string __dbg_map(const std::map<K, V> &m, __dbg_printer_T<K> printerKey, __dbg_printer_T<V> printerVal)
{
    if (m.empty())
        return "{}";

    std::string out{'{'};

    for (const auto &[k, v] : m)
        out += '"' + printerKey(k) + "\":" + printerVal(v) + ", ";

    out[out.size() - 1] = '}';

    return out;
}
inline const std::string __dbg_addr(const void *v)
{
    if (!v)
        return "nullptr";

    std::ostringstream oss;
    oss << "0x" << std::hex << reinterpret_cast<uintptr_t>(v);
    return oss.str();
}
#endif

// ==== Event constructors =================================
struct __dbg_Var
{
    std::string name;
    std::string type;
    std::string value;
    int startLine;
    int startCol;
    int endLine;
    int endCol;
};

void __dbg_emit(const std::string);
inline std::string __dbg_escape(std::string s)
{
    std::string out;
    out.reserve(s.size());
    for (char c : s)
    {
        if (c == '"' || c == '\\')
            out += '\\';
        out += c;
    }
    return out;
}

#define __DBG_JFS(n, v) '"' + n + "\":\"" + __dbg_escape(v) + '"' // Json_Field_Str
#define __DBG_JFN(n, v) '"' + n + "\":" + std::to_string(v)       // Json_Field_Num
#define __DBG_JF(n, v) '"' + n + "\":" + v                        // Json_Field
#define __DBG(v) static_cast<std::string>(debug().noloc(), v)

static std::string __dbg_gen_id(std::string file, int line)
{
    static int uid = 0;
    return file + "@" + std::to_string(line) + ":" + std::to_string(uid++);
}

inline const std::string __dbg_fmt_loc(int16_t startLine, int16_t startCol, int16_t endLine, int16_t endCol)
{
    return std::string() + __DBG_JF("loc", '{' +
                                               __DBG_JF("start", '{' + __DBG_JFN("line", startLine) + ',' + __DBG_JFN("col", startCol) + "},") +
                                               __DBG_JF("end", '{' + __DBG_JFN("line", endLine) + ',' + __DBG_JFN("col", endCol) + "}}"));
}

inline const std::string __dbg_fmt_ctx(std::string ctxId, std::string event,
                                       int16_t startLine, int16_t startCol, int16_t endLine, int16_t endCol)
{
    struct timeval now;
    gettimeofday(&now, NULL);

    return std::string() +
           __DBG_JFS("ctx_id", ctxId) + ',' +
           __DBG_JFN("time", now.tv_usec) + ',' +
           __DBG_JFS("event", event) + ',' +
           __dbg_fmt_loc(startLine, startCol, endLine, endCol);
}

inline const std::string __dbg_fmt_val(const std::string name, const std::string type, const std::string value)
{
    return std::string("") + __DBG_JFS("name", name) + ',' + __DBG_JFS("type", type) + ',' + __DBG_JFS("val", value);
}

inline void __func_enter(const std::string ctx, const std::string func_name, const struct __dbg_Var args[], unsigned args_count)
{
    std::string args_str;
    for (size_t i = 0; i < args_count; i++)
    {
        if (i == 0)
        {
            args_str = '[';
        }

        args_str += '{' + __dbg_fmt_val(args[i].name, args[i].type, args[i].value) + "," + __dbg_fmt_loc(args[i].startLine, args[i].startCol, args[i].endLine, args[i].endCol) + "},";

        if (i == args_count - 1)
        {
            args_str[args_str.size() - 1] = ']';
        }
    }
    if (args_count == 0)
        args_str = "[]";

    __dbg_emit('{' + ctx + ',' + __DBG_JFS("fn_name", func_name) + ',' + __DBG_JF("args", args_str) + '}');
}

inline void __func_exit(const std::string ctx)
{
    __dbg_emit('{' + ctx + '}');
}
inline void __func_return(const std::string ctx, std::string type, std::string returnVal)
{
    __dbg_emit('{' + ctx + ',' + __DBG_JFS("type", type) + ',' + __DBG_JFS("return_val", returnVal) + '}');
}
inline void __var_decl(const std::string ctx, std::string name, std::string type, std::string val)
{
    __dbg_emit('{' + ctx + ',' + __DBG_JF("var", "{" + __dbg_fmt_val(name, type, val) + "}") + '}');
}
inline void __var_change(const std::string ctx, std::string name, std::string type, std::string val, std::string oldVal)
{
    __dbg_emit('{' + ctx + ',' + __DBG_JF("var", "{" + __dbg_fmt_val(name, type, val) + "},") + __DBG_JFS("old_val", oldVal) + '}');
}
inline void __expr(const std::string ctx, std::string type, std::string val)
{
    __dbg_emit('{' + ctx + ',' + __DBG_JFS("type", type) + "," + __DBG_JFS("val", val) + '}');
}
inline void __loop_iter(const std::string ctx, int iteration, const struct __dbg_Var vars[], unsigned vars_count)
{
    std::string vars_str;
    for (size_t i = 0; i < vars_count; i++)
    {
        if (i == 0)
        {
            vars_str = '[';
        }

        vars_str += '{' + __dbg_fmt_val(vars[i].name, vars[i].type, vars[i].value) + "," + __dbg_fmt_loc(vars[i].startLine, vars[i].startCol, vars[i].endLine, vars[i].endCol) + "},";

        if (i == vars_count - 1)
        {
            vars_str[vars_str.size() - 1] = ']';
        }
    }
    if (vars_count == 0)
        vars_str = "[]";

    __dbg_emit('{' + ctx + ',' + __DBG_JFN("n", iteration) + "," + __DBG_JF("vars", vars_str) + '}');
}

#endif // __DBG_IMPL
