#include "nameindex.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>


struct TypeStub
{
	std::string Text;
	char const * Name(void) const {return(Text.c_str());}
};


struct ListStub
{
	std::vector<TypeStub *> Items;
	int Count(void) const {return(static_cast<int>(Items.size()));}
	TypeStub * operator [] (int index) const {return(Items[index]);}
};


TEST_CASE("lookup ignores case, takes the first match and follows the list")
{
	TypeStub gun{"Gun"};
	TypeStub rocket{"Rocket"};
	TypeStub again{"GUN"};
	ListStub list{{&gun}};
	NameIndexClass index;

	CHECK(index.Find(list, "gUN") == 0);
	CHECK(index.Find(list, "rocket") == -1);
	CHECK(index.Find(list, nullptr) == -1);

	list.Items.push_back(&rocket);
	list.Items.push_back(&again);
	CHECK(index.Find(list, "ROCKET") == 1);
	CHECK(index.Find(list, "gun") == 0);

	list.Items.erase(list.Items.begin());
	NameIndexClass::Invalidate();
	CHECK(index.Find(list, "gun") == 1);

	rocket.Text = "Laser";
	NameIndexClass::Invalidate();
	CHECK(index.Find(list, "laser") == 0);
	CHECK(index.Find(list, "rocket") == -1);
}
