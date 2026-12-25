Geant4 11.3, one thread. Build: mkdir b && cd b && cmake .. && make
Run all jobs: python3 run.py   (resumable; rerun until the count stops rising; needs Geant4 data variables set)
Analyse: python3 an.py         (reads results/; new runs are written to out/, so copy their json/csv into results/)
Figures: python3 figs.py
jobs.json lists every run with its seed. Some listed jobs were too slow and were dropped or replaced by smaller
ones (cut1um_s*, step1um_s*, step10um); only runs with a json file in results/ are used.
