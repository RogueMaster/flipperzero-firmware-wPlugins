#pragma once

#include "transport_key.h"

typedef struct Transport Transport;

void transport_key_down(Transport* transport, TransportKey key);

void transport_key_up(Transport* transport, TransportKey key);

void transport_offer(Transport* transport);

void transport_withdraw(Transport* transport);
