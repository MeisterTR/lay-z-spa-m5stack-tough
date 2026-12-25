# Test ohne Hardware

`host/test_pool.cpp` lässt die Tastenlogik aus `src/pool.cpp` am PC gegen eine simulierte Pumpe laufen: Neustart, Zieltemperatur, Klima-Modi, Tastensperre, Überlauf von `millis()`.

Mit einem beliebigen C++17-Compiler, vom Projektordner aus:

```sh
g++ -std=c++17 -Isrc -Itest/host/stubs src/pool.cpp test/host/test_pool.cpp -o test_pool
./test_pool
```

Die Simulation bildet das Verhalten der Pumpe nach bestem Wissen nach. Sie ersetzt keinen Test am Gerät.
