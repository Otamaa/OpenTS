#include "spatialgrid.h"

#include <doctest/doctest.h>

#include <cstdlib>
#include <random>
#include <vector>


struct PointStub
{
	int X = 0;
	int Y = 0;
	bool Alive = true;
	SpatialLinkStruct SpatialNode;
};


static std::vector<PointStub *> Scan(std::vector<PointStub *> const & candidates, int x, int y, int radius)
{
	std::vector<PointStub *> found;
	for (PointStub * item : candidates) {
		if (item->Alive && std::abs(item->X - x) <= radius && std::abs(item->Y - y) <= radius) {
			found.push_back(item);
		}
	}
	return(found);
}


TEST_CASE("a filtered query matches a filtered scan, order included")
{
	std::mt19937 random(12345);
	std::uniform_int_distribution<int> position(-3000, 140000);
	std::uniform_int_distribution<int> pick(0, 499);

	SpatialGridClass<PointStub> grid;
	std::vector<PointStub> items(500);
	std::vector<PointStub *> all;

	for (PointStub & item : items) {
		item.X = position(random);
		item.Y = position(random);
		grid.Add(&item, item.X, item.Y);
		all.push_back(&item);
	}

	std::vector<PointStub *> candidates;
	for (int round = 0; round < 2000; round++) {
		PointStub & moved = items[pick(random)];
		if (moved.Alive) {
			moved.X = position(random);
			moved.Y = position(random);
			grid.Move(&moved, moved.X, moved.Y);
		}

		if (round % 20 == 0) {
			PointStub & gone = items[pick(random)];
			gone.Alive = false;
			grid.Remove(&gone);
		}

		int const x = position(random);
		int const y = position(random);
		grid.Query(x, y, 6000, candidates);
		CHECK(Scan(candidates, x, y, 6000) == Scan(all, x, y, 6000));
	}
}
