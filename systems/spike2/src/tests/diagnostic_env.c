/* Developer diagnostics in the environment take effect only with the switch. */
#include "host/diagnostic_env.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { \
	fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); return 1; \
} } while (0)

static int set(const char *name, const char *value)
{
#if defined(_WIN32)
	return _putenv_s(name, value ? value : "");
#else
	return value ? setenv(name, value, 1) : unsetenv(name);
#endif
}

int main(void)
{
	CHECK(set("KIKI_VIDEO_TIMING", "1") == 0);
	CHECK(set("KIKI_DIAGNOSTICS", NULL) == 0);
	CHECK(!kiki_diagnostics_enabled());
	CHECK(kiki_diagnostic_getenv("KIKI_VIDEO_TIMING") == NULL);
	/* Only the exact value enables them. */
	static const char *const off[] = {"0", "", "true", "yes", "01", " 1"};
	for (size_t i = 0; i < sizeof(off) / sizeof(off[0]); ++i) {
		CHECK(set("KIKI_DIAGNOSTICS", off[i]) == 0);
		CHECK(kiki_diagnostic_getenv("KIKI_VIDEO_TIMING") == NULL);
	}
	CHECK(set("KIKI_DIAGNOSTICS", "1") == 0);
	const char *value = kiki_diagnostic_getenv("KIKI_VIDEO_TIMING");
	CHECK(value && strcmp(value, "1") == 0);
	CHECK(kiki_diagnostic_getenv("KIKI_UNSET_DIAGNOSTIC_FOR_TEST") == NULL);
	CHECK(set("KIKI_DIAGNOSTICS", NULL) == 0);
	CHECK(kiki_diagnostic_getenv("KIKI_VIDEO_TIMING") == NULL);
	puts("diagnostic environment: ok");
	return 0;
}
