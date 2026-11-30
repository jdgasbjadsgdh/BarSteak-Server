// A Python module's top-level literal constants (ast.literal_eval of each
// `NAME = <literal>`), for the full-run port: some reference packages keep
// their tuning tables in .py files (dumb_common/params.py,
// eub_run/profiles.py). Dicts keep order; tuples and sets become lists (a
// set in source order); `dict(k=v, ...)` calls are read as dicts. Anything
// else is skipped.

#include "fullrun_pylit.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <string>

using namespace godot;

namespace fullrun {

namespace {

struct Reader {
	const std::string &s;
	size_t i = 0;
	bool failed = false;

	explicit Reader(const std::string &text) : s(text) {}

	void space(bool newlines = true) {
		while (i < s.size()) {
			char c = s[i];
			if (c == '#') {
				while (i < s.size() && s[i] != '\n') {
					i++;
				}
			} else if (c == ' ' || c == '\t' || c == '\r' || (newlines && c == '\n') || (c == '\\' && i + 1 < s.size() && s[i + 1] == '\n')) {
				i += c == '\\' ? 2 : 1;
			} else {
				break;
			}
		}
	}
	bool eat(char c) {
		space();
		if (i < s.size() && s[i] == c) {
			i++;
			return true;
		}
		return false;
	}
	std::string name() {
		space();
		size_t start = i;
		while (i < s.size() && (std::isalnum((unsigned char)s[i]) || s[i] == '_')) {
			i++;
		}
		return s.substr(start, i - start);
	}
	Variant string_literal() {
		char quote = s[i];
		bool triple = s.compare(i, 3, std::string(3, quote)) == 0;
		i += triple ? 3 : 1;
		std::string out;
		while (i < s.size()) {
			if (triple ? s.compare(i, 3, std::string(3, quote)) == 0 : s[i] == quote) {
				i += triple ? 3 : 1;
				return String::utf8(out.c_str(), (int64_t)out.size());
			}
			if (s[i] == '\\' && i + 1 < s.size()) {
				char e = s[i + 1];
				out += e == 'n' ? '\n' : e == 't' ? '\t' : e;
				i += 2;
				continue;
			}
			out += s[i++];
		}
		failed = true;
		return Variant();
	}
	Variant number() {
		size_t start = i;
		if (s[i] == '-' || s[i] == '+') {
			i++;
		}
		bool is_float = false;
		while (i < s.size() && (std::isdigit((unsigned char)s[i]) || s[i] == '.' || s[i] == '_' || s[i] == 'e' || s[i] == 'E' ||
									   ((s[i] == '-' || s[i] == '+') && (s[i - 1] == 'e' || s[i - 1] == 'E')))) {
			is_float = is_float || s[i] == '.' || s[i] == 'e' || s[i] == 'E';
			i++;
		}
		std::string text = s.substr(start, i - start);
		text.erase(std::remove(text.begin(), text.end(), '_'), text.end());
		if (is_float) {
			return std::strtod(text.c_str(), nullptr);
		}
		return (int64_t)std::strtoll(text.c_str(), nullptr, 10);
	}
	Variant sequence(char close) {
		Array out;
		while (!eat(close)) {
			out.push_back(value());
			if (failed) {
				return Variant();
			}
			if (!eat(',')) {
				if (!eat(close)) {
					failed = true;
				}
				return out;
			}
		}
		return out;
	}
	Variant value() {
		space();
		if (i >= s.size()) {
			failed = true;
			return Variant();
		}
		char c = s[i];
		if (c == '\'' || c == '"') {
			Variant v = string_literal();
			// adjacent literals concatenate
			space();
			while (i < s.size() && (s[i] == '\'' || s[i] == '"')) {
				v = (String)v + (String)string_literal();
				space();
			}
			return v;
		}
		if (c == '-' || c == '+' || c == '.' || std::isdigit((unsigned char)c)) {
			return number();
		}
		if (c == '(' || c == '[') {
			i++;
			return sequence(c == '(' ? ')' : ']');
		}
		if (c == '{') {
			i++;
			Dictionary d;
			Array set_items;
			bool is_set = false;
			while (!eat('}')) {
				Variant key = value();
				if (failed) {
					return Variant();
				}
				if (eat(':')) {
					d[key] = value();
				} else {
					is_set = true;
					set_items.push_back(key);
				}
				if (!eat(',')) {
					if (!eat('}')) {
						failed = true;
					}
					break;
				}
			}
			return is_set ? Variant(set_items) : Variant(d);
		}
		std::string word = name();
		if (word == "True") {
			return true;
		}
		if (word == "False") {
			return false;
		}
		if (word == "None") {
			return Variant();
		}
		if (word == "dict" && eat('(')) {
			Dictionary d;
			while (!eat(')')) {
				std::string key = name();
				if (!eat('=')) {
					failed = true;
					return Variant();
				}
				d[String::utf8(key.c_str())] = value();
				if (failed) {
					return Variant();
				}
				if (!eat(',')) {
					if (!eat(')')) {
						failed = true;
					}
					break;
				}
			}
			return d;
		}
		failed = true;
		return Variant();
	}
};

} // namespace

Dictionary py_literals(const std::string &source) {
	Dictionary out;
	size_t line = 0;
	while (line < source.size()) {
		size_t end = source.find('\n', line);
		if (end == std::string::npos) {
			end = source.size();
		}
		if (line < source.size() && (std::isalpha((unsigned char)source[line]) || source[line] == '_')) {
			Reader r(source);
			r.i = line;
			std::string name = r.name();
			r.space(false);
			if (!name.empty() && r.i < source.size() && source[r.i] == '=' && (r.i + 1 >= source.size() || source[r.i + 1] != '=')) {
				r.i++;
				Variant v = r.value();
				if (!r.failed) {
					out[String::utf8(name.c_str())] = v;
					// the value's reader may have skipped the newline after
					// it: the next statement starts on the following line
					while (r.i > line && std::isspace((unsigned char)source[r.i - 1])) {
						r.i--;
					}
					end = source.find('\n', r.i);
					if (end == std::string::npos) {
						end = source.size();
					}
				} else {
					// a later non-literal binding (X = _npc_params.X) wins in
					// Python: the name is no longer this literal
					out.erase(String::utf8(name.c_str()));
				}
			}
		}
		line = end + 1;
	}
	return out;
}

} // namespace fullrun
