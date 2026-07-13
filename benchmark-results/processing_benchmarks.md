# Processing Benchmarks

Build type: Release

CPU: 12th Gen Intel(R) Core(TM) i5-12450H

Compiler: GCC 16.1.0

Logical cores: 12

OpenCV: 4.13.0

FFmpeg libavutil: 8.1.1

| Input | Operation | Backend | Workers | Avg ms | Min ms | Max ms | Stddev ms | P95 ms | FPS | Speedup |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1280x720 | full-grading-pipeline | scalar | 1 | 54.0977 | 49.8293 | 58.7731 | 3.5800 | 58.7731 | 18.4851 | 1.0000 |
| 1280x720 | full-grading-pipeline | automatic | 1 | 64.4860 | 53.5777 | 77.1237 | 8.2435 | 77.1237 | 15.5072 | 0.8389 |
| 1280x720 | full-grading-pipeline | sse4.1 | 1 | 81.4857 | 54.8658 | 95.8796 | 14.9532 | 95.8796 | 12.2721 | 0.6639 |
| 1280x720 | full-grading-pipeline | avx2 | 1 | 270.5450 | 211.1695 | 319.1173 | 45.5855 | 319.1173 | 3.6962 | 0.2000 |
| 1280x720 | full-grading-pipeline | multithreaded-scalar | 2 | 73.1498 | 41.4648 | 127.3172 | 31.2097 | 127.3172 | 13.6706 | 0.7395 |
| 1280x720 | full-grading-pipeline | multithreaded-scalar | 4 | 47.2517 | 44.7035 | 49.7774 | 1.6908 | 49.7774 | 21.1633 | 1.1449 |
| 1280x720 | histogram | scalar | 1 | 2.5878 | 2.4835 | 2.7159 | 0.0952 | 2.7159 | 386.4256 | 1.0000 |
| 1280x720 | histogram | threaded | 2 | 1.3353 | 1.1757 | 1.6140 | 0.1478 | 1.6140 | 748.9066 | 1.9380 |
| 1920x1080 | full-grading-pipeline | scalar | 1 | 271.0302 | 262.8345 | 276.9711 | 5.9874 | 276.9711 | 3.6896 | 1.0000 |
| 1920x1080 | full-grading-pipeline | automatic | 1 | 284.0250 | 260.1799 | 297.4537 | 16.9058 | 297.4537 | 3.5208 | 0.9542 |
| 1920x1080 | full-grading-pipeline | sse4.1 | 1 | 279.2026 | 271.4866 | 291.6731 | 8.9005 | 291.6731 | 3.5816 | 0.9707 |
| 1920x1080 | full-grading-pipeline | avx2 | 1 | 1297.0416 | 1270.4364 | 1322.6882 | 21.3425 | 1322.6882 | 0.7710 | 0.2090 |
| 1920x1080 | full-grading-pipeline | multithreaded-scalar | 2 | 168.1161 | 165.1232 | 169.9474 | 2.1339 | 169.9474 | 5.9483 | 1.6122 |
| 1920x1080 | full-grading-pipeline | multithreaded-scalar | 4 | 110.8863 | 103.4128 | 124.2369 | 9.4628 | 124.2369 | 9.0182 | 2.4442 |
| 1920x1080 | histogram | scalar | 1 | 2.6715 | 2.5306 | 2.7585 | 0.1006 | 2.7585 | 374.3169 | 1.0000 |
| 1920x1080 | histogram | threaded | 2 | 1.4296 | 1.3709 | 1.5079 | 0.0576 | 1.5079 | 699.4801 | 1.8687 |
| 3840x2160 | full-grading-pipeline | scalar | 1 | 989.9291 | 981.8396 | 998.0186 | 8.0895 | 998.0186 | 1.0102 | 1.0000 |
| 3840x2160 | full-grading-pipeline | automatic | 1 | 1007.0294 | 1005.8884 | 1008.1705 | 1.1410 | 1008.1705 | 0.9930 | 0.9830 |
| 3840x2160 | full-grading-pipeline | sse4.1 | 1 | 1024.1843 | 1021.7738 | 1026.5947 | 2.4105 | 1026.5947 | 0.9764 | 0.9666 |
| 3840x2160 | full-grading-pipeline | avx2 | 1 | 5653.2015 | 5490.7443 | 5815.6587 | 162.4572 | 5815.6587 | 0.1769 | 0.1751 |
| 3840x2160 | full-grading-pipeline | multithreaded-scalar | 2 | 717.6535 | 699.5058 | 735.8013 | 18.1477 | 735.8013 | 1.3934 | 1.3794 |
| 3840x2160 | full-grading-pipeline | multithreaded-scalar | 4 | 452.8017 | 401.0454 | 504.5580 | 51.7563 | 504.5580 | 2.2085 | 2.1862 |
| 3840x2160 | histogram | scalar | 1 | 3.3135 | 3.2452 | 3.3818 | 0.0683 | 3.3818 | 301.7957 | 1.0000 |
| 3840x2160 | histogram | threaded | 2 | 1.9013 | 1.8609 | 1.9416 | 0.0403 | 1.9416 | 525.9698 | 1.7428 |
