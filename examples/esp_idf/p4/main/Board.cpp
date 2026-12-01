#include "Board.h"
#include <sdkconfig.h>

namespace p4 {

const Board board{CONFIG_TMP11X_HP_PORT, CONFIG_TMP11X_SDA, CONFIG_TMP11X_SCL,
                  CONFIG_TMP11X_MUX_ADDRESS == 0 ? -1 : CONFIG_TMP11X_MUX_ADDRESS,
                  {CONFIG_TMP11X_FIRST_ADDRESS, CONFIG_TMP11X_FIRST_CHANNEL},
                  {CONFIG_TMP11X_SECOND_ADDRESS, CONFIG_TMP11X_SECOND_CHANNEL}};

}  // namespace p4
