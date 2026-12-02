#include "../tools/e7_command_contract.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    uint8_t input[WEX_BYTES], middle[WEX_BYTES], output[WEX_BYTES];
    assert(wex_range(WEX_BYTES, WEX_OFFSET, WEX_LENGTH));
    assert(!wex_range(WEX_BYTES, SIZE_MAX, 4));
    assert(!wex_range(WEX_BYTES, 1, 4));
    assert(!wex_range(WEX_BYTES, WEX_BYTES, 4));
    assert(!wex_range(WEX_BYTES, 0, 0));
    assert(!wex_range(WEX_BYTES, 0, 3));
    wex_fill(input, true); wex_fill(middle, false); wex_fill(output, false);
    assert(!wex_check(input, middle, output));
    memcpy(middle + WEX_OFFSET, input + WEX_OFFSET, WEX_LENGTH);
    memcpy(output + WEX_OFFSET, middle + WEX_OFFSET, WEX_LENGTH);
    assert(wex_check(input, middle, output));
    output[WEX_OFFSET] ^= 1; assert(!wex_check(input, middle, output));
    output[WEX_OFFSET] ^= 1;
    middle[0] ^= 1; assert(!wex_check(input, middle, output)); middle[0] ^= 1;
    input[WEX_BYTES-1] ^= 1; assert(!wex_check(input, middle, output)); input[WEX_BYTES-1] ^= 1;
    assert(wex_check(input, middle, output));
    assert(!wex_check(NULL, middle, output));
    puts("COMMAND_RANGE_ORACLE_PASS");
}
