<!-- Copyright 2026 Timothy Place -->

Cost at rest on the M4F, instructions a stereo frame (`counts_m4f.txt`):

| family | format | the order is | order 1 | order 2 | order 3 | order 4 | order 5 | order 6 | order 7 | order 8 | output |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| biquad | float | the type's | 22.5 | 22.5 | 38.8 | 38.8 | 59.9 | 59.9 | 78.3 | 78.3 |  |
| biquad | float | the spec's, of four sections | 78.3 | 78.3 | 78.3 | 78.3 | 78.3 | 78.3 | 78.3 | 78.3 | the type's |
| svf | float | the type's | 40.3 | 40.3 | 61.8 | 61.8 | 81.4 | 81.4 | 112.5 | 112.5 |  |
| svf | float | the spec's, of four sections | 112.5 | 112.5 | 112.5 | 112.5 | 112.5 | 112.5 | 112.5 | 112.5 | the type's |
| biquad | q31 | the type's | 319.5 | 319.8 | 571.4 | 571.9 | 857.1 | 857.7 | 1127.9 | 1128.5 |  |
| biquad | q31 | the spec's, of four sections | 1111.8 | 1112.4 | 1118.7 | 1119.3 | 1123.4 | 1124.0 | 1127.9 | 1128.5 | the type's |
| svf | q31 | the type's | 423.9 | 424.0 | 859.8 | 859.8 | 1423.4 | 1423.4 | 1905.0 | 1905.0 |  |
| svf | q31 | the spec's, of four sections | 1904.5 | 1904.7 | 1905.0 | 1905.0 | 1905.0 | 1905.0 | 1905.0 | 1905.0 | the type's |
| biquad | q15 | the type's | 90.7 | 90.8 | 144.2 | 145.0 | 182.1 | 182.9 | 229.8 | 230.4 |  |
| biquad | q15 | the spec's, of four sections | 227.9 | 228.8 | 229.9 | 230.6 | 229.9 | 230.6 | 229.8 | 230.4 | the type's |
| svf | q15 | the type's | 222.5 | 222.8 | 435.2 | 434.7 | 664.5 | 664.9 | 884.1 | 884.1 |  |
| svf | q15 | the spec's, of four sections | 882.2 | 881.0 | 883.8 | 884.2 | 884.0 | 884.2 | 884.1 | 884.1 | differs at orders 4, 5 |

Cost while a ramp runs on the M4F, instructions a stereo frame, every frame a ramp frame:

| family | format | order 2 | order 8 |
| --- | --- | --- | --- |
| biquad | float | 39.9 | 158.8 |
| svf | float | 73.2 | 312.9 |
| biquad | q31 | 430.5 | 1572.3 |
| svf | q31 | 593.5 | 2635.6 |
| biquad | q15 | 175.1 | 512.9 |
| svf | q15 | 378.4 | 1705.2 |

Cost at rest on the host (x86-64), instructions a stereo frame (`counts_host.txt`):

| family | format | the order is | order 1 | order 2 | order 3 | order 4 | order 5 | order 6 | order 7 | order 8 | output |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| biquad | float | the type's | 36.5 | 36.5 | 65.8 | 65.8 | 95.9 | 95.9 | 179.1 | 179.1 |  |
| biquad | float | the spec's, of four sections | 179.1 | 179.1 | 179.1 | 179.1 | 179.1 | 179.1 | 179.1 | 179.1 | the type's |
| svf | float | the type's | 55.7 | 55.7 | 96.4 | 96.4 | 143.3 | 143.3 | 186.3 | 186.3 |  |
| svf | float | the spec's, of four sections | 186.3 | 186.3 | 186.3 | 186.3 | 186.3 | 186.3 | 186.3 | 186.3 | the type's |
| biquad | q31 | the type's | 182.0 | 182.2 | 326.5 | 326.7 | 472.3 | 472.5 | 613.1 | 613.5 |  |
| biquad | q31 | the spec's, of four sections | 612.1 | 612.6 | 613.2 | 613.6 | 613.2 | 613.6 | 613.1 | 613.5 | the type's |
| svf | q31 | the type's | 354.3 | 354.6 | 685.4 | 685.4 | 1159.0 | 1159.0 | 1534.3 | 1534.3 |  |
| svf | q31 | the spec's, of four sections | 1534.0 | 1534.1 | 1534.3 | 1534.3 | 1534.3 | 1534.3 | 1534.3 | 1534.3 | the type's |
| biquad | q15 | the type's | 75.7 | 75.8 | 136.5 | 136.6 | 179.9 | 180.0 | 225.5 | 225.6 |  |
| biquad | q15 | the spec's, of four sections | 225.1 | 225.2 | 225.5 | 225.6 | 225.5 | 225.6 | 225.5 | 225.6 | the type's |
| svf | q15 | the type's | 159.6 | 160.1 | 298.4 | 298.2 | 435.3 | 435.6 | 579.9 | 580.0 |  |
| svf | q15 | the spec's, of four sections | 578.0 | 577.6 | 579.8 | 580.1 | 580.0 | 580.0 | 579.9 | 580.0 | differs at orders 4, 5 |

Cost while a ramp runs on the host (x86-64), instructions a stereo frame, every frame a ramp frame:

| family | format | order 2 | order 8 |
| --- | --- | --- | --- |
| biquad | float | 61.6 | 229.5 |
| svf | float | 107.6 | 361.4 |
| biquad | q31 | 223.5 | 823.7 |
| svf | q31 | 498.7 | 2190.3 |
| biquad | q15 | 138.6 | 410.6 |
| svf | q15 | 299.7 | 1261.9 |

Distance from the double stage, RMS in dB below full scale, a high-pass, the order in its own type (`distance.txt`, which has the low-passes, Q4.27 and q15 too; `*`: the double output passes full scale, which the format holds at its rail):

| format | signal | corner | family | order 1 | order 2 | order 3 | order 4 | order 5 | order 6 | order 7 | order 8 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| float | noise | 20 Hz | biquad | -137.9 | -82.7 | -81.6 | -79.2 | -77.2 | -76.5 | -74.5 | -74.9 |
| float | noise | 20 Hz | svf | -142.9 | -140.5 | -142.7 | -133.1 | -140.8 | -124.9 | -130.6 | -126.5 |
| float | noise | 100 Hz | biquad | -144.6 | -103.0 | -101.0 | -99.9 | -97.1 | -97.5 | -95.3 | -94.8 |
| float | noise | 100 Hz | svf | -141.9 | -140.6 | -144.2 | -144.0 | -143.1 | -139.5 | -135.4 | -127.9 |
| float | noise | 1000 Hz | biquad | -152.6 | -132.2 | -131.5 | -129.1 | -127.9 | -125.8 | -124.5 | -123.9 |
| float | noise | 1000 Hz | svf | -154.4 | -151.1 | -152.2 | -151.6 | -142.4 | -144.7 | -145.9 | -146.2 |
| float | noise | 5000 Hz | biquad | -157.1 | -150.6 | -150.1 | -149.2 | -147.7 | -147.4 | -146.2 | -145.1 |
| float | noise | 5000 Hz | svf | -153.3 | -150.6 | -149.3 | -150.6 | -150.3 | -148.9 | -145.8 | -144.4 |
| float | tone | 20 Hz | biquad | -148.4 | -85.1 | -98.9 | -93.1 | -83.8 | -78.9 | -75.4 | -75.2 |
| float | tone | 20 Hz | svf | -156.9 | -157.7 | -150.2 | -151.1 | -151.4 | -152.6 | -150.0 | -148.3 |
| float | tone | 100 Hz | biquad | -143.7 | -105.9 | -102.8 | -97.7 | -100.5 | -99.4 | -97.2 | -95.2 |
| float | tone | 100 Hz | svf | -147.2 | -149.6 | -149.0 | -148.0 | -149.1 | -147.1 | -142.5 | -136.5 |
| float | tone | 1000 Hz | biquad | -152.5 | -126.1 | -125.9 | -120.0 | -126.9 | -113.4 | -111.8 | -115.7 |
| float | tone | 1000 Hz | svf | -141.9 | -136.9 | -142.1 | -141.5 | -126.8 | -132.1 | -127.1 | -130.8 |
| float | tone | 5000 Hz | biquad | -157.1 | -154.5 | -156.5 | -151.6 | -156.9 | -150.6 | -157.7 | -153.8 |
| float | tone | 5000 Hz | svf | -151.8 | -153.2 | -156.7 | -153.2 | -156.4 | -157.0 | -156.5 | -154.7 |
| q31 | noise | 20 Hz | biquad | -182.4 | -135.6 | -133.0 | -134.0 | -132.6 | -120.4 | -133.9 | -125.7 |
| q31 | noise | 20 Hz | svf | -151.3 | -146.1 | -142.0 | -139.3 | -137.6 | -136.2 | -134.6 | -133.7 |
| q31 | noise | 100 Hz | biquad | -184.2 | -163.7 | -160.1 | -165.9 | -162.3 | -160.0 | -146.9 | -147.3 |
| q31 | noise | 100 Hz | svf | -162.0 | -156.5 | -152.4 | -150.0 | -148.5 | -146.9 | -145.0 | -143.7 |
| q31 | noise | 1000 Hz | biquad | -191.9 | -188.4 | -184.3 | -183.8 | -185.3 | -183.7 | -173.6 | -92.6* |
| q31 | noise | 1000 Hz | svf | -163.1 | -157.1 | -153.4 | -151.7 | -148.7 | -147.7 | -146.1 | -92.6* |
| q31 | noise | 5000 Hz | biquad | -192.0 | -189.7 | -190.7 | -191.7 | -188.6 | -187.5 | -186.7 | -186.7 |
| q31 | noise | 5000 Hz | svf | -181.2 | -175.9 | -169.7 | -167.2 | -161.0 | -166.2 | -162.2 | -163.5 |
| q31 | tone | 20 Hz | biquad | -182.7 | -164.0 | -163.9 | -160.7 | -172.4 | -152.0 | -163.4 | -163.1 |
| q31 | tone | 20 Hz | svf | -151.8 | -148.8 | -145.2 | -142.4 | -141.0 | -139.4 | -138.0 | -136.9 |
| q31 | tone | 100 Hz | biquad | -178.1 | -172.7 | -169.3 | -175.2 | -168.5 | -162.6 | -156.8 | -152.7 |
| q31 | tone | 100 Hz | svf | -154.9 | -152.4 | -148.4 | -146.6 | -144.6 | -143.5 | -141.1 | -140.0 |
| q31 | tone | 1000 Hz | biquad | -194.1 | -177.7 | -168.7 | -167.8 | -179.2 | -168.2 | -156.7 | -157.3 |
| q31 | tone | 1000 Hz | svf | -152.3 | -143.7 | -139.2 | -136.5 | -133.4 | -131.7 | -130.1 | -128.9 |
| q31 | tone | 5000 Hz | biquad | -195.2 | -192.3 | -194.3 | -194.8 | -195.6 | -193.2 | -194.2 | -194.8 |
| q31 | tone | 5000 Hz | svf | -187.6 | -188.9 | -195.1 | -194.6 | -195.1 | -193.2 | -194.2 | -194.8 |

Design time, one `from_spec()` (`counts_m4f.txt`, `counts_host.txt`, `links_m4f.txt`): instructions on the M4F, the largest of 20 corners and their mean; the host's mean; and the software-double and double maths routines the designer links on the M4F:

| family | format | order | M4F, largest call | M4F, mean | host, mean | software double linked |
| --- | --- | --- | --- | --- | --- | --- |
| biquad | float | 1 | 19257307 | 18704547.4 | 1075025.1 | 52 routines |
| biquad | float | 4 | 25261490 | 24092604.6 | 1074698.6 | 52 routines |
| biquad | float | 8 | 36353316 | 34212307.5 | 1037292.3 | 52 routines |
| biquad | q31 | 1 | 21150998 | 20509867.9 | 1136951.5 | 60 routines |
| biquad | q31 | 4 | 30750057 | 30024287.8 | 1256912.3 | 60 routines |
| biquad | q31 | 8 | 54496423 | 50926343.0 | 1496449.2 | 60 routines |
| biquad | q15 | 1 | 20907667 | 20411919.3 | 1128908.6 | 60 routines |
| biquad | q15 | 4 | 30568309 | 29905353.4 | 1249797.4 | 60 routines |
| biquad | q15 | 8 | 54397070 | 50716383.0 | 1489707.4 | 60 routines |
| svf | float | 1 | 62735 | 62511.1 | 61347.9 | none |
| svf | float | 4 | 60656 | 60561.1 | 59463.2 | none |
| svf | float | 8 | 55595 | 55447.0 | 54461.0 | none |
| svf | q31 | 1 | 4752789 | 982144.2 | 982676.4 | 21 routines |
| svf | q31 | 4 | 9787355 | 1998139.6 | 2004019.4 | 21 routines |
| svf | q31 | 8 | 17087272 | 3536368.1 | 3553137.5 | 21 routines |
| svf | q15 | 1 | 4753183 | 982224.7 | 982735.6 | 21 routines |
| svf | q15 | 4 | 9787362 | 1998167.6 | 2004039.4 | 21 routines |
| svf | q15 | 8 | 17087279 | 3536371.6 | 3553137.5 | 21 routines |

The corners each format makes, cycles per sample, the order asked in the spec of the largest type (`meaning.txt`, part 2); outside them `from_spec()` answers `out_of_range`:

| format | family | response | orders | lowest corner | highest corner |
| --- | --- | --- | --- | --- | --- |
| float | biquad | low-pass | 1 to 8 | 0.0001 | 0.4999 |
| float | svf | low-pass | 1 to 8 | 0.0001 | 0.4999 |
| float | biquad | high-pass | 1 to 8 | 0.0001 | 0.4999 |
| float | svf | high-pass | 1 to 8 | 0.0001 | 0.4999 |
| double | biquad | low-pass | 1 to 8 | 1e-05 | 0.49999 |
| double | svf | low-pass | 1 to 8 | 1e-05 | 0.49999 |
| double | biquad | high-pass | 1 to 8 | 1e-05 | 0.49999 |
| double | svf | high-pass | 1 to 8 | 1e-05 | 0.49999 |
| q31 | biquad | low-pass | 1 to 8 | 0.0001 | 0.4999 |
| q31 | svf | low-pass | 1 to 8 | 0.0001 | 0.49 |
| q31 | biquad | high-pass | 1 to 8 | 0.0001 | 0.4999 |
| q31 | svf | high-pass | 1 to 8 | 0.0001 | 0.49 |
| q4_27 | biquad | low-pass | 1 to 8 | 0.0001 | 0.4999 |
| q4_27 | svf | low-pass | 1 to 8 | 0.0001 | 0.49 |
| q4_27 | biquad | high-pass | 1 to 8 | 0.0001 | 0.4999 |
| q4_27 | svf | high-pass | 1 to 8 | 0.0001 | 0.49 |
| q15 | biquad | low-pass | 1 to 8 | 0.001 | 0.499 |
| q15 | svf | low-pass | 1 to 5 | 0.0001 | 0.49 |
| q15 | svf | low-pass | 6 | 0.0001 | 0.4896751 |
| q15 | svf | low-pass | 7 | 0.0001 | 0.4888927 |
| q15 | svf | low-pass | 8 | 0.0001 | 0.4881439 |
| q15 | biquad | high-pass | 1 to 8 | 0.001 | 0.499 |
| q15 | svf | high-pass | 1 to 5 | 0.0001 | 0.49 |
| q15 | svf | high-pass | 6 | 0.0001 | 0.4895305 |
| q15 | svf | high-pass | 7 | 0.0001 | 0.4889589 |
| q15 | svf | high-pass | 8 | 0.0001 | 0.4884219 |
