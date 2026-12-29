#pragma once
/* keeps in a file which pages of the engine's code were in use, and reads them ahead at the next start */
void w6_warm_start(const char *path);
void w6_warm_save(void);
