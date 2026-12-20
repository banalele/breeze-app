#include <zephyr/init.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(TEST);

namespace
{

int hello_init()
{
	LOG_INF("hello");
	return 0;
}

} // namespace

SYS_INIT(hello_init, APPLICATION, 0);
