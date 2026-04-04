#pragma once

void menu_init();
bool menu_update();    // true → запустить игру
void menu_draw();
void menu_release();   // вызвать перед запуском игры — освобождает буфер фона, пересоздаёт спрайт
int  menu_get_game();  // 0 = Sirius, 1 = Tetris, 2 = Corgi Dash