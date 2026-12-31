/*
 * T-Money (Seoul, South Korea), and the other Korean cards with the same kind of chip.
 *
 * This file only says what to look for on the card. The first version of this plugin, which found
 * out how to read the balance with a Flipper Zero:
 * Copyright 2025 Justus Perlwitz <hello@justus.pw>
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */
#include "common/chip_tmoney.h"

const ChipApplication* const chip_applications[] = {
    &tmoney_application,
    &cashbee_application,
    &namane_application,
    &moiba_application,
    &kcash_application,
    &korea_application,
    NULL,
};
