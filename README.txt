Bhrugu Setlur - bs5234@nyu.edu - N15706715 - 9 tests past - 0 tests failed

Used a simulate function to run the simulation. Function uses a while loop with if/else if 
statements to handle different opcodes. Used unsigned stack arrays for memory addresses and
registers. Sign extension handles by extracting as an int then subtracting 128 if sign bit is 1.

For the cache, I used a vector of std::list<int> where each list stores the tags in a row ordered from LRU (front) to MRU (back). I picked std::list because inserting and removing from both ends is O(1), which makes LRU eviction and promotion straightforward.
For addressing, I compute block_index = addr / blocksize, then row = block_index % num_rows and tag = block_index / num_rows. This avoids any bit manipulation and is easy to follow.
I split the cache into two methods -- access() for lw and write() for sw -- to keep the logic clean. The simulate() function then handles the L1/L2 policy: L2 is only checked on an L1 miss for reads, and both caches are always updated on writes.
The execution logic is taken from my Project 1 simulator with the cache layered on top, so the program state is unaffected by the cache.
