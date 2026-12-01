// Link stub for the one librpapp symbol data_decimator.cpp references outside itself:
// rpApp_GetError, used only by ECHECK_APP_NO_RET when the scale callback fails. The harness's and
// the self-test's callbacks always return RP_OK; aborts if reached.
#include <cstdlib>
#include "rpApp.h"
const char* rpApp_GetError(int) { abort(); }
