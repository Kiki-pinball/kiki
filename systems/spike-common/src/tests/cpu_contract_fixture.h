/* Synthetic instruction fixtures shared by the backend contract runners. */
#ifndef KIKI_CPU_CONTRACT_FIXTURE_H
#define KIKI_CPU_CONTRACT_FIXTURE_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu/cpu.h"

static bool contract_wide(kiki_cpu_model_t model);

typedef struct {
	kiki_cpu_domain_t *domain;
	kiki_cpu_t *cpu;
	kiki_cpu_model_t model;
	uint8_t *ram;
	uint64_t code;
	uint64_t data;
} fixture_t;

typedef struct {
	kiki_cpu_event_t last;
	unsigned count;
	bool stop;
	kiki_cpu_status_t stop_status;
	bool capture_status;
	uint64_t status_value;
	kiki_cpu_status_t read_status;
} event_log_t;

static unsigned checks;
static unsigned failures;

static bool check(bool condition, const char *description, int line)
{
	checks++;
	if (!condition) {
		fprintf(stderr, "line %d: %s\n", line, description);
		failures++;
	}
	return condition;
}

static bool status_is(kiki_cpu_status_t actual, kiki_cpu_status_t expected,
                      const char *expression, int line)
{
	if (actual != expected)
		fprintf(stderr, "  %s: got %s, expected %s\n", expression,
		        kiki_cpu_status_string(actual), kiki_cpu_status_string(expected));
	return check(actual == expected, expression, line);
}

#define CHECK(value) check((value), #value, __LINE__)
#define STATUS(expression, expected) \
	status_is((expression), (expected), #expression, __LINE__)
#define REQUIRE(value) do { if (!CHECK(value)) goto done; } while (0)
#define REQUIRE_OK(expression) do { \
	if (!STATUS((expression), KIKI_CPU_OK)) goto done; \
} while (0)
#define REQUIRE_STATUS(expression, expected) do { \
	if (!STATUS((expression), (expected))) goto done; \
} while (0)

static kiki_cpu_register_t reg(kiki_cpu_register_bank_t bank, uint32_t index)
{
	kiki_cpu_register_t result = { bank, index };
	return result;
}

static kiki_cpu_status_t write_value(kiki_cpu_t *cpu,
    kiki_cpu_register_bank_t bank, uint32_t index, uint64_t value)
{
	if (contract_wide(kiki_cpu_model(cpu)) && bank != KIKI_CPU_STATUS)
		return kiki_cpu_write_register(cpu, reg(bank, index), &value, sizeof(value));
	uint32_t word = (uint32_t)value;
	return kiki_cpu_write_register(cpu, reg(bank, index), &word, sizeof(word));
}

static kiki_cpu_status_t read_value(kiki_cpu_t *cpu,
    kiki_cpu_register_bank_t bank, uint32_t index, uint64_t *value)
{
	if (contract_wide(kiki_cpu_model(cpu)) && bank != KIKI_CPU_STATUS)
		return kiki_cpu_read_register(cpu, reg(bank, index), value, sizeof(*value));
	uint32_t word = 0;
	kiki_cpu_status_t result = kiki_cpu_read_register(cpu, reg(bank, index),
	                                              &word, sizeof(word));
	if (result == KIKI_CPU_OK)
		*value = word;
	return result;
}

static void emit32(uint8_t *destination, uint32_t instruction)
{
	for (unsigned byte = 0; byte < 4; ++byte)
		destination[byte] = (uint8_t)(instruction >> (byte * 8u));
}

static void fixture_close(fixture_t *fixture)
{
	if (fixture->cpu)
		kiki_cpu_destroy(fixture->cpu);
	if (fixture->domain)
		STATUS(kiki_cpu_domain_destroy(fixture->domain), KIKI_CPU_OK);
	free(fixture->ram);
	memset(fixture, 0, sizeof(*fixture));
}

static bool fixture_open(fixture_t *fixture, const kiki_cpu_backend_t *backend,
                         kiki_cpu_model_t model)
{
	memset(fixture, 0, sizeof(*fixture));
	fixture->model = model;
	fixture->code = contract_wide(model)
		? UINT64_C(0x100010000) : UINT64_C(0x10000);
	fixture->data = fixture->code + UINT64_C(0x10000);
	fixture->ram = (uint8_t *)calloc(2, KIKI_CPU_PAGE_SIZE);
	if (!CHECK(fixture->ram != NULL))
		return false;
	if (!STATUS(kiki_cpu_domain_create(backend, model, &fixture->domain), KIKI_CPU_OK) ||
	    !STATUS(kiki_cpu_create(fixture->domain, &fixture->cpu), KIKI_CPU_OK) ||
	    !STATUS(kiki_cpu_map(fixture->cpu, fixture->code, KIKI_CPU_PAGE_SIZE,
	                        KIKI_CPU_READ | KIKI_CPU_EXEC, fixture->ram), KIKI_CPU_OK) ||
	    !STATUS(kiki_cpu_map(fixture->cpu, fixture->data, KIKI_CPU_PAGE_SIZE,
	                        KIKI_CPU_READ | KIKI_CPU_WRITE,
	                        fixture->ram + KIKI_CPU_PAGE_SIZE), KIKI_CPU_OK))
		return false;
	return CHECK(kiki_cpu_model(fixture->cpu) == model);
}

static kiki_cpu_status_t execute(kiki_cpu_t *cpu, uint64_t begin, size_t bytes)
{
	kiki_cpu_run_t run = { begin, (begin & ~UINT64_C(1)) + bytes, 1000000, 16 };
	return kiki_cpu_execute(cpu, &run);
}

static void test_register_validation(const kiki_cpu_backend_t *backend,
                                     kiki_cpu_model_t model)
{
	fixture_t fixture;
	if (!fixture_open(&fixture, backend, model))
		goto done;
	uint8_t vector[16] = {0};
	uint64_t value = 0;
	size_t width = contract_wide(model) ? 8u : 4u;
	STATUS(kiki_cpu_read_register(fixture.cpu, reg(KIKI_CPU_GPR, 0), &value,
	                             width == 8 ? 4 : 8), KIKI_CPU_INVALID_ARGUMENT);
	STATUS(kiki_cpu_write_register(fixture.cpu, reg(KIKI_CPU_GPR, 0), &value, 1),
	       KIKI_CPU_INVALID_ARGUMENT);
	STATUS(kiki_cpu_read_register(fixture.cpu,
	       reg(KIKI_CPU_GPR, contract_wide(model) ? 31 : 16), &value, width),
	       KIKI_CPU_INVALID_ARGUMENT);
	STATUS(kiki_cpu_write_register(fixture.cpu, reg(KIKI_CPU_PC, 1), &value, width),
	       KIKI_CPU_INVALID_ARGUMENT);
	STATUS(kiki_cpu_read_register(fixture.cpu, reg(KIKI_CPU_STATUS, 0), &value, 8),
	       KIKI_CPU_INVALID_ARGUMENT);
	STATUS(kiki_cpu_read_register(fixture.cpu,
	       reg((kiki_cpu_register_bank_t)99, 0), &value, width), KIKI_CPU_INVALID_ARGUMENT);
	if (model == KIKI_CPU_ARMV5TE) {
		STATUS(kiki_cpu_read_register(fixture.cpu, reg(KIKI_CPU_VECTOR, 0),
		                             vector, sizeof(vector)), KIKI_CPU_NOT_SUPPORTED);
		STATUS(kiki_cpu_write_register(fixture.cpu, reg(KIKI_CPU_FP_STATUS, 0),
		                              &value, 4), KIKI_CPU_NOT_SUPPORTED);
		STATUS(kiki_cpu_write_register(fixture.cpu, reg(KIKI_CPU_TLS, 0),
		                              &value, 4), KIKI_CPU_NOT_SUPPORTED);
	} else {
		STATUS(kiki_cpu_read_register(fixture.cpu, reg(KIKI_CPU_VECTOR, 0),
		                             vector, 8), KIKI_CPU_INVALID_ARGUMENT);
		STATUS(kiki_cpu_read_register(fixture.cpu,
		       reg(KIKI_CPU_VECTOR, contract_wide(model) ? 32 : 16),
		       vector, sizeof(vector)), KIKI_CPU_INVALID_ARGUMENT);
	}
done:
	fixture_close(&fixture);
}

#endif
