/*
 * SPDX-FileCopyrightText: 2027 권경환 Kyunghwan Kwon <k@pazzk.net>
 *
 * SPDX-License-Identifier: MIT
 */

#include "CppUTest/TestHarness.h"

#include <string.h>

#include "kbvas_frame.h"

/* time, SoC, two cells */
static const uint8_t by_time[] = { 0xA1, 4, 0, 0, 0, 1, 0xA3, 1, 0xA1, 0xA7, 0, 2, 0xB1, 0xC1 };
/* session duration, battery ID, max/min of cells and temperatures */
static const uint8_t by_duration[] = { 0xB1, 4, 0, 0, 0, 3, 0xB2, 3, 'a', 'b', 'c', 0xB7, 2, 9, 8, 0xB8, 2, 7, 6 };
/* counter, encrypted VIN, SoC only */
static const uint8_t by_counter[] = { 0xC1, 2, 0, 5, 0xC2, 1, 0xA1, 0xA3, 1, 100 };

TEST_GROUP(KbvasFramer) {
	struct kbvas_framer framer;
	uint8_t frames[8][KBVAS_MAX_FRAME_SIZE];
	size_t lens[8];
	int count;

	void setup(void) {
		kbvas_framer_init(&framer);
		count = 0;
	}

	static void on_frame(const uint8_t *frame, size_t len, void *ctx) {
		auto *self = (TEST_GROUP_CppUTestGroupKbvasFramer *)ctx;
		CHECK(self->count < 8);
		memcpy(self->frames[self->count], frame, len);
		self->lens[self->count++] = len;
	}
	void feed(const void *data, size_t len) {
		kbvas_framer_feed(&framer, data, len, on_frame, this);
	}
	void flush(void) {
		kbvas_framer_flush(&framer, on_frame, this);
	}
	void check(int index, const void *expected, size_t len) {
		CHECK(index < count);
		LONGS_EQUAL(len, lens[index]);
		MEMCMP_EQUAL(expected, frames[index], len);
	}
};

TEST(KbvasFramer, ShouldDeliverOnPause_WhenOneReadingReceived) {
	feed(by_time, sizeof(by_time));
	LONGS_EQUAL(0, count);
	flush();
	LONGS_EQUAL(1, count);
	check(0, by_time, sizeof(by_time));
	flush();
	LONGS_EQUAL(1, count);
}

TEST(KbvasFramer, ShouldDeliverWhole_WhenSplitAnywhere) {
	for (size_t i = 1; i < sizeof(by_duration); i++) {
		count = 0;
		feed(by_duration, i);
		feed(&by_duration[i], sizeof(by_duration) - i);
		flush();
		LONGS_EQUAL(1, count);
		check(0, by_duration, sizeof(by_duration));
	}
	LONGS_EQUAL(0, framer.dropped);
}

TEST(KbvasFramer, ShouldSeparate_WhenReadingsAreMerged) {
	uint8_t merged[sizeof(by_time) + sizeof(by_duration) + sizeof(by_counter)];
	memcpy(merged, by_time, sizeof(by_time));
	memcpy(&merged[sizeof(by_time)], by_duration, sizeof(by_duration));
	memcpy(&merged[sizeof(by_time) + sizeof(by_duration)], by_counter, sizeof(by_counter));

	for (size_t step = 1; step <= sizeof(merged); step++) {
		count = 0;
		for (size_t i = 0; i < sizeof(merged); i += step) {
			const size_t left = sizeof(merged) - i;
			feed(&merged[i], left < step? left : step);
		}
		flush();
		LONGS_EQUAL(3, count);
		check(0, by_time, sizeof(by_time));
		check(1, by_duration, sizeof(by_duration));
		check(2, by_counter, sizeof(by_counter));
	}
}

TEST(KbvasFramer, ShouldDropIncompleteReading_WhenPaused) {
	feed(by_time, sizeof(by_time) - 1);
	flush();
	LONGS_EQUAL(0, count);
	LONGS_EQUAL(1, framer.dropped);

	feed(by_counter, sizeof(by_counter));
	flush();
	LONGS_EQUAL(1, count);
	check(0, by_counter, sizeof(by_counter));
}

TEST(KbvasFramer, ShouldDropUntilPause_WhenTagIsUnknown) {
	const uint8_t unknown[] = { 0xA9, 1, 0 };
	feed(by_time, sizeof(by_time));
	feed(unknown, sizeof(unknown));
	feed(by_counter, sizeof(by_counter)); /* boundary is not known */
	flush();
	LONGS_EQUAL(0, count);
	LONGS_EQUAL(1, framer.dropped);

	feed(by_counter, sizeof(by_counter));
	flush();
	LONGS_EQUAL(1, count);
}

TEST(KbvasFramer, ShouldDrop_WhenItDoesNotStartWithOrder) {
	feed(&by_time[6], sizeof(by_time) - 6);
	flush();
	LONGS_EQUAL(0, count);
	LONGS_EQUAL(1, framer.dropped);
}

TEST(KbvasFramer, ShouldDrop_WhenLengthOfOrderIsInvalid) {
	const uint8_t invalid[] = { 0xC1, 4, 0, 0, 0, 1, 0xA3, 1, 100 };
	feed(invalid, sizeof(invalid));
	flush();
	LONGS_EQUAL(0, count);
	LONGS_EQUAL(1, framer.dropped);
}

TEST(KbvasFramer, ShouldDeliverLongest_AndDropLongerWhole) {
	for (size_t extra = 0; extra < 2; extra++) {
		uint8_t data[KBVAS_MAX_FRAME_SIZE + 1] = { 0xA1, 4, 0, 0, 0, 1, 0xA7 };
		const size_t cells = KBVAS_MAX_FRAME_SIZE - 9 + extra;
		data[7] = (uint8_t)(cells >> 8);
		data[8] = (uint8_t)cells;
		memset(&data[9], 0xB1, cells);

		count = 0;
		feed(data, 9 + cells);
		flush();
		LONGS_EQUAL(extra? 0 : 1, count);
		if (!extra) {
			check(0, data, KBVAS_MAX_FRAME_SIZE);
		}
		LONGS_EQUAL(extra, framer.dropped);
	}
}

TEST(KbvasFramer, ShouldDeliverNothing_WhenPausedWithoutData) {
	flush();
	LONGS_EQUAL(0, count);
	LONGS_EQUAL(0, framer.dropped);
}

static void check_reading(const uint8_t *frame, size_t len,
		kbvas_order_t order, uint32_t value, size_t header) {
	struct kbvas_reading reading;
	CHECK(kbvas_frame_parse(frame, len, &reading));
	LONGS_EQUAL(order, reading.order);
	UNSIGNED_LONGS_EQUAL(value, reading.order_value);
	POINTERS_EQUAL(&frame[header], reading.data);
	LONGS_EQUAL(len - header, reading.datasize);
}

TEST(KbvasFramer, ShouldSeparateOrderFromTheRest) {
	const uint8_t late[] = { 0xA1, 4, 0xFE, 0xDC, 0xBA, 0x98, 0xA3, 1, 0 };
	const uint8_t count[] = { 0xC1, 2, 0xFF, 0xFE, 0xA3, 1, 0 };
	check_reading(by_time, sizeof(by_time), KBVAS_ORDER_TIMESTAMP, 1, 6);
	check_reading(by_duration, sizeof(by_duration), KBVAS_ORDER_SESSION_DURATION, 3, 6);
	check_reading(by_counter, sizeof(by_counter), KBVAS_ORDER_COUNTER, 5, 4);
	check_reading(late, sizeof(late), KBVAS_ORDER_TIMESTAMP, 0xFEDCBA98, 6);
	check_reading(count, sizeof(count), KBVAS_ORDER_COUNTER, 0xFFFE, 4);
}

TEST(KbvasFramer, ShouldNotParse_WhenOrderIsMissingWrongOrAlone) {
	struct kbvas_reading reading;
	const uint8_t no_order[] = { 0xA3, 1, 100, 0xA4, 1, 100 };
	const uint8_t wrong_length[] = { 0xC1, 4, 0, 0, 0, 1, 0xA3, 1, 100 };
	CHECK(!kbvas_frame_parse(no_order, sizeof(no_order), &reading));
	CHECK(!kbvas_frame_parse(wrong_length, sizeof(wrong_length), &reading));
	for (size_t len = 0; len <= 6; len++) {
		CHECK(!kbvas_frame_parse(by_time, len, &reading));
	}
}
