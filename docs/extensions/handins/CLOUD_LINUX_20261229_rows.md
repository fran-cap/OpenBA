# CLOUD_LINUX_20261229: every row of the kernel runs

`kernel_bench` (`tests/bench/README.md`), run 1 in full and the ratio of run 2, a second run of the same executable a
few minutes later. Times in ns per call. The summary is in `CLOUD_LINUX_20261229.md`.

| kernel | size | objects | cache | old ns | new ns | new / old | quartiles | samples | run 2 |
|---|---|---|---|---|---|---|---|---|---|
| assign_candidates: the picks | x1 | in order | warm | 7,739,992 | 464,937 | 0.059 | 0.058 - 0.063 | 16 | 0.061 |
| assign_candidates: the picks | x1 | in order | cold L2 | 7,846,682 | 668,005 | 0.085 | 0.084 - 0.085 | 16 | 0.084 |
| assign_candidates: the picks | x1 | in order | cold L3 | 8,428,678 | 713,661 | 0.085 | 0.082 - 0.087 | 16 | 0.085 |
| breed_scan: 300 pastures | x1 | in order | warm | 3,083 | 1,874 | 0.600 | 0.574 - 0.631 | 1920 | 0.654 |
| breed_scan: 300 pastures | x1 | in order | cold L2 | 4,494 | 3,245 | 0.722 | 0.706 - 0.879 | 198 | 0.733 |
| breed_scan: 300 pastures | x1 | in order | cold L3 | 8,734 | 6,750 | 0.736 | 0.674 - 0.844 | 16 | 0.758 |
| building_scan: the ice's buildings | x1 | in order | warm | 318,421 | 8,394 | 0.026 | 0.025 - 0.028 | 184 | 0.026 |
| building_scan: the ice's buildings | x1 | in order | cold L2 | 322,405 | 10,243 | 0.032 | 0.031 - 0.033 | 96 | 0.032 |
| building_scan: the ice's buildings | x1 | in order | cold L3 | 762,424 | 21,646 | 0.029 | 0.028 - 0.030 | 16 | 0.029 |
| cell_rect: 40 pastures stamped | x1 | in order | warm | 36,518 | 15,529 | 0.426 | 0.408 - 0.446 | 1065 | 0.426 |
| cell_rect: 40 pastures stamped | x1 | in order | cold L2 | 69,693 | 53,286 | 0.765 | 0.722 - 0.793 | 126 | 0.553 |
| cell_rect: 40 pastures stamped | x1 | in order | cold L3 | 142,122 | 92,806 | 0.732 | 0.624 - 0.939 | 16 | 0.664 |
| cell_rect: 200 fields asked, no match | x1 | in order | warm | 41,497 | 46,020 | 1.088 | 1.032 - 1.148 | 619 | 1.060 |
| cell_rect: 200 fields asked, no match | x1 | in order | cold L2 | 92,384 | 101,084 | 1.101 | 1.038 - 1.200 | 110 | 1.065 |
| cell_rect: 200 fields asked, no match | x1 | in order | cold L3 | 190,837 | 216,165 | 1.187 | 1.028 - 1.256 | 16 | 1.075 |
| draw_gather: a frame's Clean | x1 | in order | warm | 198,437 | 28,169 | 0.144 | 0.134 - 0.154 | 233 | 0.183 |
| draw_gather: a frame's Clean | x1 | in order | cold L2 | 192,149 | 41,434 | 0.208 | 0.196 - 0.223 | 99 | 0.248 |
| draw_gather: a frame's Clean | x1 | in order | cold L3 | 533,442 | 65,359 | 0.121 | 0.117 - 0.140 | 16 | 0.165 |
| entitylist_ahead: 80 visits, empty ticks | x1 | in order | warm | 3,828 | 3,691 | 0.965 | 0.914 - 1.003 | 2000 | 0.965 |
| entitylist_ahead: 80 visits, empty ticks | x1 | in order | cold L2 | 11,232 | 10,382 | 0.929 | 0.874 - 0.978 | 171 | 0.924 |
| entitylist_ahead: 80 visits, empty ticks | x1 | in order | cold L3 | 11,701 | 10,559 | 0.914 | 0.880 - 0.964 | 16 | 0.869 |
| entitylist_ahead: 80 visits, ticks of arithmetic | x1 | in order | warm | 38,468 | 16,824 | 0.442 | 0.417 - 0.463 | 1024 | 0.460 |
| entitylist_ahead: 80 visits, ticks of arithmetic | x1 | in order | cold L2 | 38,805 | 17,090 | 0.438 | 0.419 - 0.461 | 156 | 0.459 |
| entitylist_ahead: 80 visits, ticks of arithmetic | x1 | in order | cold L3 | 41,793 | 17,173 | 0.418 | 0.390 - 0.448 | 16 | 0.427 |
| habitat_memo: one update | x1 | in order | warm | 8,128 | 5,416 | 0.666 | 0.605 - 0.720 | 2000 | 0.641 |
| habitat_memo: one update | x1 | in order | cold L2 | 12,118 | 8,818 | 0.759 | 0.678 - 0.809 | 172 | 0.735 |
| habitat_memo: one update | x1 | in order | cold L3 | 25,432 | 19,862 | 0.791 | 0.673 - 0.893 | 16 | 0.730 |
| home_rows: AssignCitizens' costs | x1 | in order | warm | 2,373,898 | 828,711 | 0.350 | 0.346 - 0.352 | 19 | 0.343 |
| home_rows: AssignCitizens' costs | x1 | in order | cold L2 | 2,425,880 | 883,952 | 0.363 | 0.359 - 0.368 | 17 | 0.361 |
| home_rows: AssignCitizens' costs | x1 | in order | cold L3 | 2,733,457 | 1,024,296 | 0.374 | 0.367 - 0.381 | 16 | 0.377 |
| inventory_sort: by name | x1 | in order | warm | 215,294 | 20,464 | 0.096 | 0.094 - 0.099 | 253 | 0.096 |
| inventory_sort: by name | x1 | in order | cold L2 | 227,576 | 22,254 | 0.103 | 0.097 - 0.107 | 106 | 0.101 |
| inventory_sort: by name | x1 | in order | cold L3 | 259,256 | 31,898 | 0.124 | 0.121 - 0.145 | 16 | 0.110 |
| key_order_cursor: a save's table | x1 | in order | warm | 1,749,019 | 144,482 | 0.079 | 0.078 - 0.085 | 30 | 0.077 |
| key_order_cursor: a save's table | x1 | in order | cold L2 | 2,011,386 | 297,402 | 0.151 | 0.101 - 0.160 | 23 | 0.117 |
| key_order_cursor: a save's table | x1 | in order | cold L3 | 2,609,153 | 710,333 | 0.281 | 0.187 - 0.306 | 16 | 0.136 |
| nearest: GRIDPOS against main, 200 queries | x1 | in order | warm | 116,454 | 72,630 | 0.620 | 0.586 - 0.648 | 311 | 0.534 |
| nearest: GRIDPOS against main, 200 queries | x1 | in order | cold L2 | 144,822 | 81,580 | 0.557 | 0.508 - 0.582 | 99 | 0.496 |
| nearest: GRIDPOS against main, 200 queries | x1 | in order | cold L3 | 256,849 | 114,039 | 0.438 | 0.413 - 0.484 | 16 | 0.437 |
| nearest: main against retail, 200 queries | x1 | in order | warm | 260,527 | 135,828 | 0.528 | 0.489 - 0.574 | 146 | 0.551 |
| nearest: main against retail, 200 queries | x1 | in order | cold L2 | 251,570 | 138,868 | 0.560 | 0.513 - 0.600 | 77 | 0.567 |
| nearest: main against retail, 200 queries | x1 | in order | cold L3 | 216,087 | 127,140 | 0.587 | 0.545 - 0.607 | 16 | 0.553 |
| reference_slots: every saved id | x1 | in order | warm | 102,049 | 1,979 | 0.020 | 0.019 - 0.020 | 64 | 0.020 |
| reference_slots: every saved id | x1 | in order | cold L2 | 110,016 | 10,633 | 0.096 | 0.086 - 0.099 | 126 | 0.087 |
| reference_slots: every saved id | x1 | in order | cold L3 | 163,850 | 23,971 | 0.148 | 0.142 - 0.156 | 16 | 0.107 |
| region_pair: 1,000 distances | x1 | in order | warm | 10,030 | 5,796 | 0.576 | 0.566 - 0.586 | 2000 | 0.610 |
| region_pair: 1,000 distances | x1 | in order | cold L2 | 36,284 | 20,029 | 0.566 | 0.539 - 0.592 | 145 | 0.589 |
| region_pair: 1,000 distances | x1 | in order | cold L3 | 58,240 | 31,329 | 0.531 | 0.516 - 0.544 | 16 | 0.517 |
| residence_stock: every home | x1 | in order | warm | 3,526 | 3,560 | 1.012 | 1.005 - 1.023 | 1996 | 0.987 |
| residence_stock: every home | x1 | in order | cold L2 | 8,420 | 7,056 | 0.840 | 0.819 - 0.851 | 174 | 0.835 |
| residence_stock: every home | x1 | in order | cold L3 | 22,935 | 19,763 | 0.867 | 0.785 - 0.940 | 16 | 0.883 |
| resource_tally: CountResources | x1 | in order | warm | 3,491 | 3,660 | 1.027 | 0.974 - 1.093 | 2000 | 1.112 |
| resource_tally: CountResources | x1 | in order | cold L2 | 5,497 | 6,865 | 1.220 | 1.163 - 1.317 | 165 | 1.167 |
| resource_tally: CountResources | x1 | in order | cold L3 | 15,455 | 18,658 | 1.166 | 1.091 - 1.299 | 16 | 1.241 |
| road_cells: a rebuild's scan | x1 | in order | warm | 166,207 | 27,408 | 0.172 | 0.157 - 0.178 | 305 | 0.218 |
| road_cells: a rebuild's scan | x1 | in order | cold L2 | 177,738 | 31,865 | 0.183 | 0.166 - 0.191 | 104 | 0.223 |
| road_cells: a rebuild's scan | x1 | in order | cold L3 | 485,477 | 56,918 | 0.114 | 0.112 - 0.119 | 16 | 0.109 |
| sorted_members: a PostUpdate frame | x1 | in order | warm | 24,465 | 15,108 | 0.617 | 0.611 - 0.624 | 1461 | 0.619 |
| sorted_members: a PostUpdate frame | x1 | in order | cold L2 | 96,371 | 53,930 | 0.559 | 0.533 - 0.588 | 116 | 0.592 |
| sorted_members: a PostUpdate frame | x1 | in order | cold L3 | 274,557 | 120,477 | 0.437 | 0.424 - 0.471 | 16 | 0.497 |
| town_roster: FindHome prescan | x1 | in order | warm | 1,536 | < 10 | 0.003 | 0.002 - 0.003 | 523 | 0.002 |
| town_roster: FindHome prescan | x1 | in order | cold L2 | 8,263 | 204 | 0.025 | 0.022 - 0.026 | 164 | 0.020 |
| town_roster: FindHome prescan | x1 | in order | cold L3 | 29,065 | 1,488 | 0.057 | 0.044 - 0.064 | 16 | 0.029 |
| town_roster: residence scan | x1 | in order | warm | 279 | 18 | 0.064 | 0.062 - 0.065 | 2000 | 0.064 |
| town_roster: residence scan | x1 | in order | cold L2 | 4,556 | 194 | 0.043 | 0.039 - 0.048 | 165 | 0.049 |
| town_roster: residence scan | x1 | in order | cold L3 | 10,119 | 1,464 | 0.137 | 0.116 - 0.154 | 16 | 0.080 |
| town_roster: FindSpouse, nobody | x1 | in order | warm | 813 | 352 | 0.431 | 0.424 - 0.442 | 2000 | 0.437 |
| town_roster: FindSpouse, nobody | x1 | in order | cold L2 | 4,674 | 1,024 | 0.219 | 0.211 - 0.228 | 169 | 0.223 |
| town_roster: FindSpouse, nobody | x1 | in order | cold L3 | 15,192 | 4,257 | 0.286 | 0.272 - 0.316 | 16 | 0.220 |
| town_roster: birth counts | x1 | in order | warm | 547 | 1,320 | 2.415 | 2.406 - 2.423 | 2000 | 2.377 |
| town_roster: birth counts | x1 | in order | cold L2 | 4,726 | 2,784 | 0.593 | 0.574 - 0.622 | 166 | 0.617 |
| town_roster: birth counts | x1 | in order | cold L3 | 17,092 | 11,070 | 0.648 | 0.623 - 0.686 | 16 | 0.588 |
| town_roster: anyone sick | x1 | in order | warm | 420 | < 10 | 0.007 | 0.007 - 0.008 | 2000 | 0.007 |
| town_roster: anyone sick | x1 | in order | cold L2 | 3,916 | 137 | 0.035 | 0.032 - 0.038 | 170 | 0.023 |
| town_roster: anyone sick | x1 | in order | cold L3 | 11,623 | 757 | 0.062 | 0.050 - 0.073 | 16 | 0.033 |
| tree_blocks: a slice of the leaves' scan | x1 | in order | warm | 31,862 | 23,555 | 0.736 | 0.691 - 0.778 | 1008 | 0.693 |
| tree_blocks: a slice of the leaves' scan | x1 | in order | cold L2 | 41,445 | 32,150 | 0.767 | 0.688 - 0.827 | 138 | 0.724 |
| tree_blocks: a slice of the leaves' scan | x1 | in order | cold L3 | 69,745 | 70,809 | 0.946 | 0.888 - 1.067 | 16 | 0.912 |
| type_rows: FindNext, a kept list | x1 | in order | warm | 36,101 | 389 | 0.011 | 0.010 - 0.011 | 750 | 0.011 |
| type_rows: FindNext, a kept list | x1 | in order | cold L2 | 259,293 | 1,541 | 0.006 | 0.006 - 0.007 | 98 | 0.007 |
| type_rows: FindNext, a kept list | x1 | in order | cold L3 | 788,625 | 7,384 | 0.009 | 0.008 - 0.010 | 16 | 0.005 |
| type_rows: FindNext after a change | x1 | in order | warm | 41,342 | 7,600 | 0.186 | 0.175 - 0.190 | 1016 | 0.203 |
| type_rows: FindNext after a change | x1 | in order | cold L2 | 167,852 | 10,422 | 0.063 | 0.058 - 0.066 | 125 | 0.069 |
| type_rows: FindNext after a change | x1 | in order | cold L3 | 340,458 | 22,672 | 0.061 | 0.037 - 0.077 | 16 | 0.030 |
| work_bucket_index: 10 searches | x1 | in order | warm | 20,771 | 3,375 | 0.161 | 0.152 - 0.166 | 2000 | 0.160 |
| work_bucket_index: 10 searches | x1 | in order | cold L2 | 28,006 | 6,066 | 0.218 | 0.208 - 0.228 | 182 | 0.217 |
| work_bucket_index: 10 searches | x1 | in order | cold L3 | 70,033 | 20,653 | 0.287 | 0.250 - 0.308 | 16 | 0.284 |
| zone_fill: the whole map | x1 | in order | warm | 491,078 | 377,132 | 0.765 | 0.700 - 0.796 | 69 | 0.821 |
| zone_fill: the whole map | x1 | in order | cold L2 | 477,940 | 362,023 | 0.761 | 0.719 - 0.777 | 52 | 0.786 |
| zone_fill: the whole map | x1 | in order | cold L3 | 431,608 | 351,602 | 0.801 | 0.766 - 0.840 | 16 | 0.807 |
| building_scan: the ice's buildings | x1 | shuffled | warm | 324,058 | 8,546 | 0.026 | 0.025 - 0.028 | 179 | 0.026 |
| building_scan: the ice's buildings | x1 | shuffled | cold L2 | 326,764 | 10,356 | 0.032 | 0.031 - 0.033 | 95 | 0.032 |
| building_scan: the ice's buildings | x1 | shuffled | cold L3 | 890,186 | 27,665 | 0.031 | 0.030 - 0.032 | 16 | 0.030 |
| draw_gather: a frame's Clean | x1 | shuffled | warm | 90,433 | 22,780 | 0.246 | 0.224 - 0.257 | 435 | 0.249 |
| draw_gather: a frame's Clean | x1 | shuffled | cold L2 | 99,604 | 36,548 | 0.362 | 0.335 - 0.379 | 128 | 0.360 |
| draw_gather: a frame's Clean | x1 | shuffled | cold L3 | 404,836 | 60,132 | 0.145 | 0.137 - 0.179 | 16 | 0.173 |
| entitylist_ahead: 80 visits, empty ticks | x1 | shuffled | warm | 2,876 | 2,792 | 0.974 | 0.913 - 1.012 | 2000 | 0.959 |
| entitylist_ahead: 80 visits, empty ticks | x1 | shuffled | cold L2 | 12,336 | 10,865 | 0.890 | 0.820 - 0.955 | 191 | 0.910 |
| entitylist_ahead: 80 visits, empty ticks | x1 | shuffled | cold L3 | 13,604 | 12,490 | 0.893 | 0.849 - 0.945 | 16 | 0.833 |
| entitylist_ahead: 80 visits, ticks of arithmetic | x1 | shuffled | warm | 63,214 | 19,276 | 0.307 | 0.292 - 0.328 | 742 | 0.318 |
| entitylist_ahead: 80 visits, ticks of arithmetic | x1 | shuffled | cold L2 | 61,063 | 20,108 | 0.332 | 0.319 - 0.345 | 159 | 0.328 |
| entitylist_ahead: 80 visits, ticks of arithmetic | x1 | shuffled | cold L3 | 51,866 | 22,564 | 0.458 | 0.379 - 0.483 | 16 | 0.341 |
| home_rows: AssignCitizens' costs | x1 | shuffled | warm | 2,379,182 | 829,422 | 0.349 | 0.347 - 0.353 | 19 | 0.330 |
| home_rows: AssignCitizens' costs | x1 | shuffled | cold L2 | 3,470,804 | 1,149,642 | 0.351 | 0.329 - 0.366 | 16 | 0.362 |
| home_rows: AssignCitizens' costs | x1 | shuffled | cold L3 | 4,460,538 | 1,559,743 | 0.352 | 0.342 - 0.372 | 16 | 0.362 |
| nearest: GRIDPOS against main, 200 queries | x1 | shuffled | warm | 144,726 | 83,618 | 0.567 | 0.505 - 0.662 | 254 | 0.530 |
| nearest: GRIDPOS against main, 200 queries | x1 | shuffled | cold L2 | 147,242 | 83,989 | 0.552 | 0.499 - 0.606 | 96 | 0.462 |
| nearest: GRIDPOS against main, 200 queries | x1 | shuffled | cold L3 | 166,240 | 64,680 | 0.406 | 0.377 - 0.450 | 16 | 0.437 |
| nearest: main against retail, 200 queries | x1 | shuffled | warm | 131,320 | 72,478 | 0.551 | 0.525 - 0.567 | 283 | 0.545 |
| nearest: main against retail, 200 queries | x1 | shuffled | cold L2 | 154,384 | 78,910 | 0.560 | 0.505 - 0.576 | 115 | 0.576 |
| nearest: main against retail, 200 queries | x1 | shuffled | cold L3 | 193,125 | 115,418 | 0.575 | 0.511 - 0.669 | 16 | 0.549 |
| reference_slots: every saved id | x1 | shuffled | warm | 175,695 | 2,066 | 0.012 | 0.012 - 0.012 | 42 | 0.012 |
| reference_slots: every saved id | x1 | shuffled | cold L2 | 203,774 | 9,084 | 0.047 | 0.044 - 0.048 | 119 | 0.060 |
| reference_slots: every saved id | x1 | shuffled | cold L3 | 267,173 | 26,866 | 0.095 | 0.092 - 0.116 | 16 | 0.115 |
| residence_stock: every home | x1 | shuffled | warm | 3,725 | 3,620 | 0.973 | 0.967 - 0.985 | 1943 | 0.974 |
| residence_stock: every home | x1 | shuffled | cold L2 | 8,027 | 6,230 | 0.777 | 0.766 - 0.790 | 197 | 0.842 |
| residence_stock: every home | x1 | shuffled | cold L3 | 17,108 | 16,208 | 0.970 | 0.900 - 1.046 | 16 | 0.764 |
| resource_tally: CountResources | x1 | shuffled | warm | 3,532 | 4,359 | 1.228 | 1.177 - 1.286 | 2000 | 1.098 |
| resource_tally: CountResources | x1 | shuffled | cold L2 | 6,249 | 7,511 | 1.191 | 1.122 - 1.259 | 195 | 1.107 |
| resource_tally: CountResources | x1 | shuffled | cold L3 | 10,817 | 12,358 | 1.129 | 1.105 - 1.217 | 16 | 0.840 |
| sorted_members: a PostUpdate frame | x1 | shuffled | warm | 24,700 | 15,293 | 0.619 | 0.612 - 0.625 | 1445 | 0.620 |
| sorted_members: a PostUpdate frame | x1 | shuffled | cold L2 | 66,878 | 39,804 | 0.597 | 0.581 - 0.611 | 149 | 0.551 |
| sorted_members: a PostUpdate frame | x1 | shuffled | cold L3 | 164,822 | 74,086 | 0.453 | 0.382 - 0.635 | 16 | 0.512 |
| town_roster: FindHome prescan | x1 | shuffled | warm | 1,747 | < 10 | 0.002 | 0.002 - 0.002 | 94 | 0.002 |
| town_roster: FindHome prescan | x1 | shuffled | cold L2 | 4,862 | 112 | 0.023 | 0.021 - 0.026 | 204 | 0.026 |
| town_roster: FindHome prescan | x1 | shuffled | cold L3 | 19,079 | 502 | 0.026 | 0.021 - 0.030 | 16 | 0.032 |
| town_roster: residence scan | x1 | shuffled | warm | 290 | 18 | 0.062 | 0.061 - 0.065 | 2000 | 0.063 |
| town_roster: residence scan | x1 | shuffled | cold L2 | 2,424 | 124 | 0.050 | 0.046 - 0.054 | 205 | 0.051 |
| town_roster: residence scan | x1 | shuffled | cold L3 | 5,256 | 500 | 0.090 | 0.085 - 0.120 | 16 | 0.102 |
| town_roster: FindSpouse, nobody | x1 | shuffled | warm | 820 | 350 | 0.426 | 0.422 - 0.429 | 2000 | 0.476 |
| town_roster: FindSpouse, nobody | x1 | shuffled | cold L2 | 2,865 | 704 | 0.245 | 0.238 - 0.255 | 205 | 0.259 |
| town_roster: FindSpouse, nobody | x1 | shuffled | cold L3 | 7,334 | 1,942 | 0.265 | 0.244 - 0.290 | 16 | 0.239 |
| town_roster: birth counts | x1 | shuffled | warm | 560 | 1,332 | 2.390 | 2.353 - 2.437 | 2000 | 1.854 |
| town_roster: birth counts | x1 | shuffled | cold L2 | 2,960 | 2,022 | 0.680 | 0.650 - 0.717 | 202 | 0.669 |
| town_roster: birth counts | x1 | shuffled | cold L3 | 7,375 | 4,939 | 0.634 | 0.581 - 0.656 | 16 | 0.622 |
| town_roster: anyone sick | x1 | shuffled | warm | 431 | < 10 | 0.007 | 0.007 - 0.008 | 203 | 0.007 |
| town_roster: anyone sick | x1 | shuffled | cold L2 | 2,552 | 84 | 0.033 | 0.032 - 0.035 | 206 | 0.036 |
| town_roster: anyone sick | x1 | shuffled | cold L3 | 5,546 | 260 | 0.046 | 0.038 - 0.054 | 16 | 0.038 |
| tree_blocks: a slice of the leaves' scan | x1 | shuffled | warm | 30,124 | 21,659 | 0.708 | 0.661 - 0.766 | 1045 | 0.755 |
| tree_blocks: a slice of the leaves' scan | x1 | shuffled | cold L2 | 37,948 | 29,516 | 0.773 | 0.696 - 0.839 | 153 | 0.804 |
| tree_blocks: a slice of the leaves' scan | x1 | shuffled | cold L3 | 74,517 | 73,117 | 0.973 | 0.887 - 1.007 | 16 | 0.941 |
| work_bucket_index: 10 searches | x1 | shuffled | warm | 20,726 | 3,371 | 0.161 | 0.153 - 0.166 | 2000 | 0.162 |
| work_bucket_index: 10 searches | x1 | shuffled | cold L2 | 30,733 | 7,351 | 0.239 | 0.226 - 0.248 | 150 | 0.230 |
| work_bucket_index: 10 searches | x1 | shuffled | cold L3 | 43,113 | 12,075 | 0.279 | 0.267 - 0.290 | 16 | 0.263 |
| assign_candidates: the picks | x4 | in order | warm | 68,960,664 | 697,152 | 0.010 | 0.010 - 0.010 | 16 | 0.010 |
| assign_candidates: the picks | x4 | in order | cold L2 | 76,336,725 | 746,183 | 0.010 | 0.008 - 0.010 | 16 | 0.010 |
| assign_candidates: the picks | x4 | in order | cold L3 | 100,036,303 | 897,094 | 0.009 | 0.009 - 0.010 | 16 | 0.013 |
| building_scan: the ice's buildings | x4 | in order | warm | 1,819,999 | 22,903 | 0.012 | 0.012 - 0.013 | 32 | 0.011 |
| building_scan: the ice's buildings | x4 | in order | cold L2 | 1,836,638 | 25,838 | 0.014 | 0.013 - 0.014 | 27 | 0.012 |
| building_scan: the ice's buildings | x4 | in order | cold L3 | 4,497,014 | 49,686 | 0.011 | 0.011 - 0.011 | 16 | 0.010 |
| cell_rect: 40 pastures stamped | x4 | in order | warm | 285,809 | 229,938 | 0.802 | 0.722 - 0.879 | 119 | 0.609 |
| cell_rect: 40 pastures stamped | x4 | in order | cold L2 | 293,616 | 238,066 | 0.819 | 0.759 - 0.869 | 67 | 0.564 |
| cell_rect: 40 pastures stamped | x4 | in order | cold L3 | 371,684 | 392,835 | 1.043 | 0.996 - 1.139 | 16 | 0.662 |
| cell_rect: 200 fields asked, no match | x4 | in order | warm | 606,892 | 664,465 | 1.108 | 1.046 - 1.164 | 48 | 1.104 |
| cell_rect: 200 fields asked, no match | x4 | in order | cold L2 | 602,771 | 666,115 | 1.089 | 1.057 - 1.133 | 36 | 1.091 |
| cell_rect: 200 fields asked, no match | x4 | in order | cold L3 | 586,000 | 652,926 | 1.124 | 1.111 - 1.149 | 16 | 1.127 |
| draw_gather: a frame's Clean | x4 | in order | warm | 819,030 | 129,432 | 0.168 | 0.145 - 0.176 | 56 | 0.174 |
| draw_gather: a frame's Clean | x4 | in order | cold L2 | 814,137 | 155,255 | 0.193 | 0.184 - 0.206 | 42 | 0.218 |
| draw_gather: a frame's Clean | x4 | in order | cold L3 | 1,641,192 | 216,500 | 0.135 | 0.128 - 0.147 | 16 | 0.160 |
| entitylist_ahead: 80 visits, empty ticks | x4 | in order | warm | 9,755 | 8,972 | 0.919 | 0.873 - 0.957 | 1455 | 0.926 |
| entitylist_ahead: 80 visits, empty ticks | x4 | in order | cold L2 | 10,273 | 9,460 | 0.922 | 0.847 - 0.972 | 167 | 0.906 |
| entitylist_ahead: 80 visits, empty ticks | x4 | in order | cold L3 | 11,158 | 10,183 | 0.941 | 0.684 - 0.958 | 16 | 0.888 |
| entitylist_ahead: 80 visits, ticks of arithmetic | x4 | in order | warm | 32,624 | 14,692 | 0.451 | 0.432 - 0.469 | 1186 | 0.447 |
| entitylist_ahead: 80 visits, ticks of arithmetic | x4 | in order | cold L2 | 33,142 | 15,340 | 0.462 | 0.442 - 0.480 | 146 | 0.452 |
| entitylist_ahead: 80 visits, ticks of arithmetic | x4 | in order | cold L3 | 37,526 | 16,038 | 0.439 | 0.399 - 0.486 | 16 | 0.437 |
| habitat_memo: one update | x4 | in order | warm | 35,750 | 11,361 | 0.312 | 0.274 - 0.347 | 1192 | 0.324 |
| habitat_memo: one update | x4 | in order | cold L2 | 46,412 | 16,493 | 0.354 | 0.304 - 0.424 | 137 | 0.354 |
| habitat_memo: one update | x4 | in order | cold L3 | 85,650 | 37,744 | 0.406 | 0.343 - 0.461 | 16 | 0.358 |
| home_rows: AssignCitizens' costs | x4 | in order | warm | 47,784,024 | 15,842,582 | 0.334 | 0.330 - 0.337 | 16 | 0.329 |
| home_rows: AssignCitizens' costs | x4 | in order | cold L2 | 47,761,327 | 15,781,279 | 0.329 | 0.328 - 0.335 | 16 | 0.330 |
| home_rows: AssignCitizens' costs | x4 | in order | cold L3 | 38,734,794 | 13,086,364 | 0.337 | 0.335 - 0.351 | 16 | 0.339 |
| inventory_sort: by name | x4 | in order | warm | 3,474,980 | 222,261 | 0.064 | 0.062 - 0.065 | 17 | 0.063 |
| inventory_sort: by name | x4 | in order | cold L2 | 3,511,220 | 219,300 | 0.062 | 0.062 - 0.067 | 16 | 0.066 |
| inventory_sort: by name | x4 | in order | cold L3 | 3,785,666 | 259,042 | 0.068 | 0.065 - 0.072 | 16 | 0.065 |
| key_order_cursor: a save's table | x4 | in order | warm | 9,097,787 | 967,320 | 0.105 | 0.088 - 0.114 | 16 | 0.101 |
| key_order_cursor: a save's table | x4 | in order | cold L2 | 9,243,881 | 1,067,842 | 0.117 | 0.112 - 0.125 | 16 | 0.124 |
| key_order_cursor: a save's table | x4 | in order | cold L3 | 10,019,710 | 1,457,403 | 0.146 | 0.132 - 0.152 | 16 | 0.122 |
| nearest: GRIDPOS against main, 200 queries | x4 | in order | warm | 103,705 | 63,050 | 0.605 | 0.583 - 0.625 | 351 | 0.657 |
| nearest: GRIDPOS against main, 200 queries | x4 | in order | cold L2 | 190,400 | 88,542 | 0.470 | 0.430 - 0.481 | 98 | 0.641 |
| nearest: GRIDPOS against main, 200 queries | x4 | in order | cold L3 | 303,569 | 132,297 | 0.397 | 0.369 - 0.442 | 16 | 0.543 |
| nearest: main against retail, 200 queries | x4 | in order | warm | 166,439 | 102,744 | 0.614 | 0.592 - 0.647 | 219 | 0.572 |
| nearest: main against retail, 200 queries | x4 | in order | cold L2 | 251,190 | 169,096 | 0.673 | 0.642 - 0.749 | 79 | 0.660 |
| nearest: main against retail, 200 queries | x4 | in order | cold L3 | 379,628 | 298,000 | 0.777 | 0.743 - 0.809 | 16 | 0.690 |
| reference_slots: every saved id | x4 | in order | warm | 446,488 | 8,289 | 0.018 | 0.018 - 0.019 | 131 | 0.026 |
| reference_slots: every saved id | x4 | in order | cold L2 | 493,222 | 38,586 | 0.079 | 0.075 - 0.083 | 70 | 0.082 |
| reference_slots: every saved id | x4 | in order | cold L3 | 584,219 | 86,758 | 0.149 | 0.140 - 0.161 | 16 | 0.147 |
| region_pair: 1,000 distances | x4 | in order | warm | 15,406 | 10,258 | 0.663 | 0.642 - 0.678 | 2000 | 0.673 |
| region_pair: 1,000 distances | x4 | in order | cold L2 | 47,005 | 24,717 | 0.527 | 0.512 - 0.544 | 150 | 0.543 |
| region_pair: 1,000 distances | x4 | in order | cold L3 | 58,304 | 32,232 | 0.559 | 0.529 - 0.573 | 16 | 0.567 |
| residence_stock: every home | x4 | in order | warm | 14,898 | 14,123 | 0.955 | 0.902 - 0.978 | 1926 | 0.819 |
| residence_stock: every home | x4 | in order | cold L2 | 40,954 | 30,094 | 0.737 | 0.682 - 0.789 | 149 | 0.768 |
| residence_stock: every home | x4 | in order | cold L3 | 72,283 | 48,937 | 0.798 | 0.750 - 0.807 | 16 | 0.720 |
| resource_tally: CountResources | x4 | in order | warm | 18,852 | 15,166 | 0.804 | 0.767 - 0.851 | 1711 | 0.985 |
| resource_tally: CountResources | x4 | in order | cold L2 | 26,424 | 21,592 | 0.816 | 0.785 - 0.852 | 160 | 0.653 |
| resource_tally: CountResources | x4 | in order | cold L3 | 47,032 | 40,534 | 0.891 | 0.817 - 0.924 | 16 | 0.587 |
| road_cells: a rebuild's scan | x4 | in order | warm | 665,873 | 125,429 | 0.189 | 0.185 - 0.227 | 76 | 0.237 |
| road_cells: a rebuild's scan | x4 | in order | cold L2 | 655,443 | 131,401 | 0.205 | 0.198 - 0.233 | 54 | 0.243 |
| road_cells: a rebuild's scan | x4 | in order | cold L3 | 1,609,872 | 195,970 | 0.118 | 0.116 - 0.130 | 16 | 0.120 |
| sorted_members: a PostUpdate frame | x4 | in order | warm | 220,122 | 170,488 | 0.792 | 0.739 - 0.848 | 153 | 0.676 |
| sorted_members: a PostUpdate frame | x4 | in order | cold L2 | 477,580 | 254,108 | 0.530 | 0.506 - 0.564 | 56 | 0.573 |
| sorted_members: a PostUpdate frame | x4 | in order | cold L3 | 1,054,392 | 446,136 | 0.442 | 0.407 - 0.491 | 16 | 0.418 |
| town_roster: FindHome prescan | x4 | in order | warm | 6,559 | < 10 | 0.001 | 0.001 - 0.001 | 91 | 0.001 |
| town_roster: FindHome prescan | x4 | in order | cold L2 | 29,561 | 222 | 0.007 | 0.006 - 0.009 | 164 | 0.006 |
| town_roster: FindHome prescan | x4 | in order | cold L3 | 87,810 | 959 | 0.011 | 0.009 - 0.012 | 16 | 0.007 |
| town_roster: residence scan | x4 | in order | warm | 1,159 | 52 | 0.045 | 0.044 - 0.046 | 2000 | 0.045 |
| town_roster: residence scan | x4 | in order | cold L2 | 15,252 | 221 | 0.014 | 0.013 - 0.016 | 175 | 0.020 |
| town_roster: residence scan | x4 | in order | cold L3 | 27,162 | 1,056 | 0.039 | 0.036 - 0.041 | 16 | 0.034 |
| town_roster: FindSpouse, nobody | x4 | in order | warm | 3,114 | 1,653 | 0.532 | 0.524 - 0.536 | 2000 | 0.533 |
| town_roster: FindSpouse, nobody | x4 | in order | cold L2 | 18,324 | 3,730 | 0.205 | 0.191 - 0.220 | 164 | 0.201 |
| town_roster: FindSpouse, nobody | x4 | in order | cold L3 | 54,100 | 10,637 | 0.195 | 0.192 - 0.221 | 16 | 0.153 |
| town_roster: birth counts | x4 | in order | warm | 2,194 | 5,232 | 2.398 | 2.345 - 2.423 | 2000 | 2.437 |
| town_roster: birth counts | x4 | in order | cold L2 | 21,860 | 9,732 | 0.446 | 0.427 - 0.461 | 161 | 0.490 |
| town_roster: birth counts | x4 | in order | cold L3 | 50,770 | 29,061 | 0.549 | 0.519 - 0.647 | 16 | 0.386 |
| town_roster: anyone sick | x4 | in order | warm | 1,614 | < 10 | 0.002 | 0.002 - 0.003 | 1355 | 0.002 |
| town_roster: anyone sick | x4 | in order | cold L2 | 13,894 | 133 | 0.010 | 0.009 - 0.010 | 171 | 0.006 |
| town_roster: anyone sick | x4 | in order | cold L3 | 32,167 | 386 | 0.011 | 0.009 - 0.013 | 16 | 0.009 |
| tree_blocks: a slice of the leaves' scan | x4 | in order | warm | 145,490 | 93,372 | 0.633 | 0.568 - 0.789 | 225 | 0.584 |
| tree_blocks: a slice of the leaves' scan | x4 | in order | cold L2 | 219,842 | 163,892 | 0.731 | 0.669 - 0.830 | 83 | 0.670 |
| tree_blocks: a slice of the leaves' scan | x4 | in order | cold L3 | 254,266 | 210,934 | 0.847 | 0.811 - 0.874 | 16 | 0.801 |
| type_rows: FindNext, a kept list | x4 | in order | warm | 658,414 | 2,338 | 0.004 | 0.003 - 0.004 | 90 | 0.004 |
| type_rows: FindNext, a kept list | x4 | in order | cold L2 | 1,135,397 | 5,458 | 0.005 | 0.005 - 0.005 | 42 | 0.005 |
| type_rows: FindNext, a kept list | x4 | in order | cold L3 | 2,500,522 | 15,127 | 0.007 | 0.006 - 0.007 | 16 | 0.003 |
| type_rows: FindNext after a change | x4 | in order | warm | 567,614 | 47,795 | 0.084 | 0.080 - 0.090 | 93 | 0.089 |
| type_rows: FindNext after a change | x4 | in order | cold L2 | 658,470 | 50,436 | 0.077 | 0.075 - 0.080 | 60 | 0.081 |
| type_rows: FindNext after a change | x4 | in order | cold L3 | 2,061,043 | 79,819 | 0.042 | 0.037 - 0.053 | 16 | 0.043 |
| work_bucket_index: 10 searches | x4 | in order | warm | 79,249 | 11,971 | 0.148 | 0.140 - 0.156 | 642 | 0.145 |
| work_bucket_index: 10 searches | x4 | in order | cold L2 | 86,619 | 18,043 | 0.205 | 0.196 - 0.215 | 152 | 0.201 |
| work_bucket_index: 10 searches | x4 | in order | cold L3 | 127,127 | 31,719 | 0.244 | 0.235 - 0.259 | 16 | 0.229 |
| zone_fill: the whole map | x4 | in order | warm | 1,439,169 | 1,123,773 | 0.779 | 0.775 - 0.789 | 24 | 0.768 |
| zone_fill: the whole map | x4 | in order | cold L2 | 1,470,030 | 1,137,374 | 0.767 | 0.760 - 0.788 | 21 | 0.788 |
| zone_fill: the whole map | x4 | in order | cold L3 | 1,584,228 | 1,272,370 | 0.786 | 0.761 - 0.798 | 16 | 0.792 |
| building_scan: the ice's buildings | x4 | shuffled | warm | 1,300,031 | 14,630 | 0.011 | 0.011 - 0.012 | 46 | 0.011 |
| building_scan: the ice's buildings | x4 | shuffled | cold L2 | 1,308,870 | 15,688 | 0.012 | 0.012 - 0.012 | 37 | 0.012 |
| building_scan: the ice's buildings | x4 | shuffled | cold L3 | 3,131,720 | 35,108 | 0.011 | 0.011 - 0.012 | 16 | 0.010 |
| draw_gather: a frame's Clean | x4 | shuffled | warm | 497,919 | 105,240 | 0.214 | 0.203 - 0.250 | 84 | 0.222 |
| draw_gather: a frame's Clean | x4 | shuffled | cold L2 | 531,604 | 149,511 | 0.284 | 0.267 - 0.307 | 56 | 0.313 |
| draw_gather: a frame's Clean | x4 | shuffled | cold L3 | 1,316,849 | 209,912 | 0.160 | 0.153 - 0.165 | 16 | 0.190 |
| entitylist_ahead: 80 visits, empty ticks | x4 | shuffled | warm | 10,349 | 9,251 | 0.892 | 0.835 - 0.934 | 2000 | 0.898 |
| entitylist_ahead: 80 visits, empty ticks | x4 | shuffled | cold L2 | 11,934 | 10,636 | 0.892 | 0.802 - 0.962 | 193 | 0.891 |
| entitylist_ahead: 80 visits, empty ticks | x4 | shuffled | cold L3 | 13,643 | 11,869 | 0.848 | 0.792 - 0.907 | 16 | 0.849 |
| entitylist_ahead: 80 visits, ticks of arithmetic | x4 | shuffled | warm | 53,982 | 16,727 | 0.310 | 0.297 - 0.326 | 838 | 0.314 |
| entitylist_ahead: 80 visits, ticks of arithmetic | x4 | shuffled | cold L2 | 52,423 | 19,997 | 0.379 | 0.349 - 0.398 | 166 | 0.379 |
| entitylist_ahead: 80 visits, ticks of arithmetic | x4 | shuffled | cold L3 | 57,832 | 21,426 | 0.368 | 0.359 - 0.391 | 16 | 0.355 |
| home_rows: AssignCitizens' costs | x4 | shuffled | warm | 38,118,078 | 12,480,501 | 0.328 | 0.327 - 0.330 | 16 | 0.328 |
| home_rows: AssignCitizens' costs | x4 | shuffled | cold L2 | 38,075,412 | 12,615,479 | 0.331 | 0.330 - 0.333 | 16 | 0.329 |
| home_rows: AssignCitizens' costs | x4 | shuffled | cold L3 | 40,664,649 | 14,974,194 | 0.347 | 0.340 - 0.351 | 16 | 0.333 |
| nearest: GRIDPOS against main, 200 queries | x4 | shuffled | warm | 109,459 | 66,184 | 0.623 | 0.580 - 0.668 | 270 | 0.621 |
| nearest: GRIDPOS against main, 200 queries | x4 | shuffled | cold L2 | 140,084 | 74,554 | 0.530 | 0.484 - 0.543 | 117 | 0.523 |
| nearest: GRIDPOS against main, 200 queries | x4 | shuffled | cold L3 | 235,024 | 96,988 | 0.426 | 0.396 - 0.457 | 16 | 0.505 |
| nearest: main against retail, 200 queries | x4 | shuffled | warm | 167,225 | 103,164 | 0.616 | 0.595 - 0.642 | 219 | 0.587 |
| nearest: main against retail, 200 queries | x4 | shuffled | cold L2 | 201,712 | 138,111 | 0.681 | 0.634 - 0.736 | 94 | 0.639 |
| nearest: main against retail, 200 queries | x4 | shuffled | cold L3 | 480,318 | 307,970 | 0.662 | 0.631 - 0.685 | 16 | 0.670 |
| reference_slots: every saved id | x4 | shuffled | warm | 1,436,212 | 34,286 | 0.024 | 0.022 - 0.026 | 41 | 0.012 |
| reference_slots: every saved id | x4 | shuffled | cold L2 | 1,782,418 | 78,294 | 0.044 | 0.042 - 0.049 | 27 | 0.046 |
| reference_slots: every saved id | x4 | shuffled | cold L3 | 2,094,201 | 164,828 | 0.079 | 0.076 - 0.081 | 16 | 0.081 |
| residence_stock: every home | x4 | shuffled | warm | 33,075 | 17,644 | 0.534 | 0.497 - 0.558 | 1121 | 0.839 |
| residence_stock: every home | x4 | shuffled | cold L2 | 114,771 | 68,523 | 0.595 | 0.551 - 0.645 | 108 | 0.699 |
| residence_stock: every home | x4 | shuffled | cold L3 | 170,758 | 120,766 | 0.699 | 0.581 - 0.771 | 16 | 0.663 |
| resource_tally: CountResources | x4 | shuffled | warm | 21,725 | 16,096 | 0.743 | 0.702 - 0.779 | 1482 | 0.783 |
| resource_tally: CountResources | x4 | shuffled | cold L2 | 43,956 | 33,906 | 0.784 | 0.713 - 0.826 | 134 | 0.836 |
| resource_tally: CountResources | x4 | shuffled | cold L3 | 74,335 | 46,041 | 0.593 | 0.553 - 0.622 | 16 | 0.646 |
| sorted_members: a PostUpdate frame | x4 | shuffled | warm | 265,906 | 173,874 | 0.641 | 0.603 - 0.702 | 135 | 0.603 |
| sorted_members: a PostUpdate frame | x4 | shuffled | cold L2 | 344,896 | 194,102 | 0.547 | 0.495 - 0.605 | 62 | 0.514 |
| sorted_members: a PostUpdate frame | x4 | shuffled | cold L3 | 626,536 | 265,254 | 0.432 | 0.401 - 0.464 | 16 | 0.409 |
| town_roster: FindHome prescan | x4 | shuffled | warm | 7,911 | < 10 | 0.001 | 0.001 - 0.001 | 115 | 0.001 |
| town_roster: FindHome prescan | x4 | shuffled | cold L2 | 20,018 | 125 | 0.006 | 0.005 - 0.007 | 184 | 0.005 |
| town_roster: FindHome prescan | x4 | shuffled | cold L3 | 56,001 | 521 | 0.009 | 0.008 - 0.010 | 16 | 0.007 |
| town_roster: residence scan | x4 | shuffled | warm | 1,198 | 52 | 0.043 | 0.043 - 0.044 | 2000 | 0.039 |
| town_roster: residence scan | x4 | shuffled | cold L2 | 8,272 | 178 | 0.021 | 0.020 - 0.023 | 192 | 0.025 |
| town_roster: residence scan | x4 | shuffled | cold L3 | 14,804 | 524 | 0.033 | 0.030 - 0.038 | 16 | 0.030 |
| town_roster: FindSpouse, nobody | x4 | shuffled | warm | 3,082 | 1,642 | 0.531 | 0.527 - 0.534 | 2000 | 0.406 |
| town_roster: FindSpouse, nobody | x4 | shuffled | cold L2 | 11,228 | 2,370 | 0.211 | 0.203 - 0.219 | 188 | 0.291 |
| town_roster: FindSpouse, nobody | x4 | shuffled | cold L3 | 40,615 | 6,338 | 0.148 | 0.130 - 0.168 | 16 | 0.165 |
| town_roster: birth counts | x4 | shuffled | warm | 2,330 | 5,439 | 2.335 | 2.302 - 2.351 | 2000 | 2.292 |
| town_roster: birth counts | x4 | shuffled | cold L2 | 12,777 | 7,275 | 0.579 | 0.545 - 0.609 | 183 | 0.532 |
| town_roster: birth counts | x4 | shuffled | cold L3 | 35,512 | 14,756 | 0.428 | 0.394 - 0.484 | 16 | 0.466 |
| town_roster: anyone sick | x4 | shuffled | warm | 1,770 | < 10 | 0.002 | 0.002 - 0.002 | 142 | 0.004 |
| town_roster: anyone sick | x4 | shuffled | cold L2 | 9,827 | 88 | 0.009 | 0.009 - 0.009 | 191 | 0.008 |
| town_roster: anyone sick | x4 | shuffled | cold L3 | 20,689 | 354 | 0.016 | 0.012 - 0.022 | 16 | 0.012 |
| tree_blocks: a slice of the leaves' scan | x4 | shuffled | warm | 133,255 | 80,630 | 0.605 | 0.544 - 0.690 | 250 | 0.655 |
| tree_blocks: a slice of the leaves' scan | x4 | shuffled | cold L2 | 179,306 | 127,516 | 0.709 | 0.647 - 0.773 | 101 | 0.738 |
| tree_blocks: a slice of the leaves' scan | x4 | shuffled | cold L3 | 271,864 | 211,741 | 0.765 | 0.717 - 0.840 | 16 | 0.831 |
| work_bucket_index: 10 searches | x4 | shuffled | warm | 79,788 | 11,990 | 0.147 | 0.139 - 0.156 | 638 | 0.145 |
| work_bucket_index: 10 searches | x4 | shuffled | cold L2 | 87,642 | 17,588 | 0.196 | 0.177 - 0.206 | 150 | 0.206 |
| work_bucket_index: 10 searches | x4 | shuffled | cold L3 | 121,446 | 30,356 | 0.247 | 0.230 - 0.266 | 16 | 0.234 |
