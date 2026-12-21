#ifndef KIKI_CONTROL_JSON_H
#define KIKI_CONTROL_JSON_H

/* Minimal JSON emitters shared by the control link's frame builders.
 *
 * The control link is deliberately dependency-free -- the runtime links no JSON
 * library, which is what lets the engine host, the control GUI and the runtime
 * server share the protocol header without pulling in one another's
 * dependencies -- so frames are appended by hand. These keep the escaping and
 * separator rules in one place instead of once per builder. Header-only for the
 * same reason: no new translation unit, no link order to get right. */

#include <cstdio>
#include <string>

namespace kiki {
namespace control {

inline void jsonEscape(std::string &out, const char *s) {
	out.push_back('"');
	for (; s && *s; ++s) {
		const unsigned char c = static_cast<unsigned char>(*s);
		switch (c) {
		case '"': out += "\\\""; break;
		case '\\': out += "\\\\"; break;
		case '\n': out += "\\n"; break;
		case '\r': out += "\\r"; break;
		case '\t': out += "\\t"; break;
		default:
			if (c < 0x20) {
				char buf[8];
				snprintf(buf, sizeof(buf), "\\u%04x", c);
				out += buf;
			} else {
				out.push_back(static_cast<char>(c));
			}
		}
	}
	out.push_back('"');
}

inline void jsonKey(std::string &out, bool &first, const char *key) {
	if (!first) out.push_back(',');
	first = false;
	jsonEscape(out, key);
	out.push_back(':');
}

inline void jsonStr(std::string &out, bool &first, const char *key,
	const char *value) {
	jsonKey(out, first, key);
	jsonEscape(out, value);
}

inline void jsonInt(std::string &out, bool &first, const char *key,
	long long value) {
	jsonKey(out, first, key);
	out += std::to_string(value);
}

inline void jsonUint(std::string &out, bool &first, const char *key,
	unsigned long long value) {
	jsonKey(out, first, key);
	out += std::to_string(value);
}

inline void jsonBool(std::string &out, bool &first, const char *key,
	bool value) {
	jsonKey(out, first, key);
	out += value ? "true" : "false";
}

}  // namespace control
}  // namespace kiki

#endif
