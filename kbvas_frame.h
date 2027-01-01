/*
 * SPDX-FileCopyrightText: 2027 권경환 Kyunghwan Kwon <k@pazzk.net>
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef KOREA_BATTERY_VAS_FRAME_H
#define KOREA_BATTERY_VAS_FRAME_H

#if defined(__cplusplus)
extern "C" {
#endif

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* One reading with battery ID, 192 cells and 255 temperatures takes 729 bytes.
 * A longer one is dropped as a whole, never cut. */
#if !defined(KBVAS_MAX_FRAME_SIZE)
#define KBVAS_MAX_FRAME_SIZE			1024
#endif

/**
 * @brief Callback for a complete reading.
 *
 * @param[in] frame Reading, starting with its order TLV(A1, B1 or C1). Valid
 *                  only during the call.
 * @param[in] len   Length of the reading in bytes.
 * @param[in] ctx   User-defined context.
 */
typedef void (*kbvas_frame_callback_t)(const uint8_t *frame, size_t len,
		void *ctx);

/**
 * @brief Finds readings in a TCP stream.
 *
 * A reading has no length of its own. It starts with an order TLV and lasts
 * until the next one or until the vehicle pauses. Keep one per connection.
 */
struct kbvas_framer {
	uint8_t buf[KBVAS_MAX_FRAME_SIZE];
	size_t len;     /* bytes in buf */
	size_t parsed;  /* bytes of the complete TLVs in buf */
	bool skipping;  /* out of sync until the next pause */
	uint32_t dropped; /* number of readings dropped */
};

void kbvas_framer_init(struct kbvas_framer *self);

/**
 * @brief Feeds received bytes, split or merged in any way.
 *
 * The last reading stays until the next one starts or
 * @ref kbvas_framer_flush is called.
 */
void kbvas_framer_feed(struct kbvas_framer *self,
		const void *data, size_t datasize,
		kbvas_frame_callback_t cb, void *ctx);

/**
 * @brief Ends the current reading. To be called on a pause and on close.
 *
 * Vehicles send every 3 seconds, so a pause of a second is between readings.
 * An incomplete reading is dropped, and the framer is in sync again.
 */
void kbvas_framer_flush(struct kbvas_framer *self,
		kbvas_frame_callback_t cb, void *ctx);

#if defined(__cplusplus)
}
#endif

#endif /* KOREA_BATTERY_VAS_FRAME_H */
