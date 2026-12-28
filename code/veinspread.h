/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstddef>
#include <vector>


class VeinSpreadClass
{
	public:
		struct SeedType {
			int Cell;
			int Heir;
		};

		/*
		 * Hands every orphaned cell that is connected to a seed to that seed's heir. The
		 * seeds spread in step, so a patch between two heirs is split where they meet.
		 *
		 * neighbors(cell, visit) calls visit for each cell beside the one given.
		 * claim(cell, heir) must leave is_orphan(cell) false.
		 */
		template<typename Neighbors, typename IsOrphan, typename Claim>
		static int Take_Over(std::vector<SeedType> frontier, Neighbors neighbors, IsOrphan is_orphan, Claim claim)
		{
			int claimed = 0;

			auto take = [&](int cell, int heir) {
				claim(cell, heir);
				claimed++;
			};

			// A seed can itself be orphaned when both owners had laid claim to it.
			for (SeedType const & seed : frontier) {
				if (is_orphan(seed.Cell)) {
					take(seed.Cell, seed.Heir);
				}
			}

			for (std::size_t next = 0; next < frontier.size(); next++) {
				SeedType const from = frontier[next];
				neighbors(from.Cell, [&](int cell) {
					if (is_orphan(cell)) {
						take(cell, from.Heir);
						frontier.push_back({cell, from.Heir});
					}
				});
			}

			return(claimed);
		}
};
