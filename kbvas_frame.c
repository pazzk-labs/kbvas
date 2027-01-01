/*
 * SPDX-FileCopyrightText: 2027 권경환 Kyunghwan Kwon <k@pazzk.net>
 *
 * SPDX-License-Identifier: MIT
 */

#include "kbvas_frame.h"

#include <string.h>

static bool is_order(uint8_t type)
{
	return type == 0xA1 || type == 0xB1 || type == 0xC1;
}

static bool is_known(uint8_t type)
{
	return (type >= 0xA1 && type <= 0xA8) ||
		type == 0xB1 || type == 0xB2 || type == 0xB7 || type == 0xB8 ||
		type == 0xC1 || type == 0xC2;
}

/* only the cell voltages have a 2-byte length */
static size_t get_header_size(uint8_t type)
{
	return type == 0xA7? 3 : 2;
}

static size_t get_tlv_size(const uint8_t *tlv)
{
	const size_t len = tlv[0] == 0xA7?
		(size_t)tlv[1] << 8 | tlv[2] : tlv[1];
	return get_header_size(tlv[0]) + len;
}

static bool is_order_valid(const uint8_t *tlv)
{
	return tlv[1] == (tlv[0] == 0xC1? 2 : 4);
}

static void drop(struct kbvas_framer *self)
{
	self->len = 0;
	self->parsed = 0;
	self->skipping = true;
	self->dropped++;
}

static void deliver(struct kbvas_framer *self,
		kbvas_frame_callback_t cb, void *ctx)
{
	const size_t len = self->parsed;

	if (len > 0 && cb) {
		(*cb)(self->buf, len, ctx);
	}

	self->len -= len;
	self->parsed = 0;
	memmove(self->buf, &self->buf[len], self->len);
}

/* returns false when it is out of sync */
static bool put(struct kbvas_framer *self, uint8_t byte,
		kbvas_frame_callback_t cb, void *ctx)
{
	if (self->len == self->parsed) { /* the first byte of a TLV */
		if (!is_known(byte) || (self->len == 0 && !is_order(byte))) {
			return false;
		}
		if (is_order(byte)) {
			deliver(self, cb, ctx);
		}
	}

	if (self->len >= sizeof(self->buf)) {
		return false;
	}
	self->buf[self->len++] = byte;

	const uint8_t *tlv = &self->buf[self->parsed];
	const size_t received = self->len - self->parsed;

	if (received < get_header_size(tlv[0])) {
		return true;
	}
	if (is_order(tlv[0]) && !is_order_valid(tlv)) {
		return false;
	}
	if (received == get_tlv_size(tlv)) {
		self->parsed = self->len;
	}

	return true;
}

void kbvas_framer_feed(struct kbvas_framer *self,
		const void *data, size_t datasize,
		kbvas_frame_callback_t cb, void *ctx)
{
	const uint8_t *p = (const uint8_t *)data;

	for (size_t i = 0; i < datasize && !self->skipping; i++) {
		if (!put(self, p[i], cb, ctx)) {
			drop(self);
		}
	}
}

void kbvas_framer_flush(struct kbvas_framer *self,
		kbvas_frame_callback_t cb, void *ctx)
{
	if (self->len != self->parsed) {
		drop(self);
	}

	deliver(self, cb, ctx);
	self->skipping = false;
}

bool kbvas_frame_parse(const uint8_t *frame, size_t len,
		struct kbvas_reading *reading)
{
	if (len < 2 || !is_order(frame[0]) || !is_order_valid(frame)) {
		return false;
	}

	const size_t header = get_tlv_size(frame);

	if (len <= header) {
		return false;
	}

	uint32_t value = 0;
	for (size_t i = get_header_size(frame[0]); i < header; i++) {
		value = value << 8 | frame[i];
	}

	*reading = (struct kbvas_reading) {
		.order = (kbvas_order_t)frame[0],
		.order_value = value,
		.data = &frame[header],
		.datasize = len - header,
	};

	return true;
}

void kbvas_framer_init(struct kbvas_framer *self)
{
	memset(self, 0, sizeof(*self));
}
