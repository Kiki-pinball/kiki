/* Exercise the supported CPU models without linking another frontend. */
#include "cpu/cpu_dynarmic.h"
#include "cpu_contract_arm32.h"

static bool contract_wide(kiki_cpu_model_t model)
{
	(void)model;
	return false;
}

int main(int argc, char **argv)
{
	if (argc != 2)
		return 2;
	kiki_cpu_model_t model;
	if (!strcmp(argv[1], "armv5te"))
		model = KIKI_CPU_ARMV5TE;
	else if (!strcmp(argv[1], "armv7"))
		model = KIKI_CPU_ARMV7;
	else
		return 2;
	const kiki_cpu_backend_t *backend = kiki_cpu_dynarmic_backend();
	if (!CHECK(backend != NULL))
		return 1;
	test_arm32_arithmetic(backend, model);
	test_thumb_compare_branch(backend, model);
	test_arm32_core_lane_moves(backend, model);
	test_arm32_dsp_results(backend, model);
	test_register_validation(backend, model);

	kiki_cpu_domain_t *domain = NULL;
	STATUS(kiki_cpu_domain_create(backend, (kiki_cpu_model_t)99, &domain),
	       KIKI_CPU_INVALID_ARGUMENT);
	CHECK(!domain);
	if (domain)
		STATUS(kiki_cpu_domain_destroy(domain), KIKI_CPU_OK);
	printf("%s CPU contracts: %u checks, %u failures\n", argv[1], checks, failures);
	return failures ? 1 : 0;
}
