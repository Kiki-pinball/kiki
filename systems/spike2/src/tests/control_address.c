#include "control/kiki_control_server.h"

int main(void)
{
	const char *defaults[] = {NULL, "", "127.0.0.1"};
	for (size_t i = 0; i < sizeof(defaults) / sizeof(defaults[0]); ++i) {
		const char *address = kiki_control_bind_address(defaults[i]);
		if (!address || strcmp(address, "127.0.0.1"))
			return 1;
	}
	const char *explicit_bind = kiki_control_bind_address("0.0.0.0");
	if (!explicit_bind || strcmp(explicit_bind, "0.0.0.0"))
		return 1;
	if (kiki_control_bind_address("*") || kiki_control_bind_address(" ") ||
	    kiki_control_bind_address("localhost") || kiki_control_bind_address("127.0.0.1:47800"))
		return 1;
	return 0;
}
