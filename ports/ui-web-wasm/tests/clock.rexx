/* Exercise the Classic entry point and the clock service in standalone WASI. */
stamp = time()
say stamp
if length(stamp) <> 8 | substr(stamp,3,1) <> ':' | substr(stamp,6,1) <> ':' then exit 1
