/* ============================================================================
 * 控制台贪吃蛇（Windows）
 * 功能：双缓冲零闪烁 / 宽字符中文渲染 / 难度三档 / Beep 音效 / 暂停 / 胜负判定
 *   MinGW / Code::Blocks 命令行：gcc snake_game.c -o snake.exe
 *   Visual Studio：直接 Build 即可（Beep 由 windows.h 自带声明）
 * ========================================================================== */

#include <stdio.h>
#include <stdlib.h>
#include <windows.h>
#include <conio.h>
#include <time.h>

#define WIDTH       40
#define HEIGHT      25
#define STATUS_LINE 0
#define GAME_TOP    1
#define GAME_BOTTOM (HEIGHT - 1)
#define GAME_LEFT   0
#define GAME_RIGHT  (WIDTH - 1)

#define SNAKE_HEAD  L'@'
#define SNAKE_BODY  L'*'
#define FOOD        L'O'
#define WALL        L'#'

#define MAP_FREE_MAX ((WIDTH - 2) * (HEIGHT - 3))
#define MAX_SNAKE_LEN (MAP_FREE_MAX + 4)

#define BACKGROUND_WHITE    (BACKGROUND_RED | BACKGROUND_GREEN | BACKGROUND_BLUE | BACKGROUND_INTENSITY)
#define BACKGROUND_DARKBLUE (BACKGROUND_BLUE)
#define FOREGROUND_WHITE    (FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY)

typedef enum
{
    DIFF_EASY = 0,
    DIFF_NORMAL = 1,
    DIFF_HARD = 2,
    DIFF_COUNT = 3
} DiffLevel;//enum枚举，给整数起名字

static const int speedInit[DIFF_COUNT] = { 160, 120, 85 };  /* 初始帧间隔(ms) */
static const int speedStep[DIFF_COUNT] = { 8, 10, 14 };     /* 每级提速的毫秒数 */
static const int speedMin[DIFF_COUNT]  = { 90, 70, 48 };    /* 速度下限，防无限加速 */
static const wchar_t *diffName[DIFF_COUNT] =
{
    L"EASY  ", L"NORMAL", L"HARD  "
};//L代表宽字符

HANDLE hOut;//控制台输出句柄，h0ut代表输出装备，后面调用api用
SMALL_RECT rect;//Windows自带的结构体，有Left、Right、Top、Bottom，用来设置当前可见区域
CHAR_INFO buffer[HEIGHT][WIDTH];//后台画布，能保存信息和颜色，buffer是名字

int snakeX[MAX_SNAKE_LEN];
int snakeY[MAX_SNAKE_LEN];
int len;
int dirX, dirY;
int foodX, foodY;
int score;
int level;
int speed;
int isPause;
int isGameOver;

DiffLevel difficulty;

void GameOver(void);//

static int IsWideChar(wchar_t c)
{
    return (c >= 0x1100 && (
            c <= 0x115F ||
            c == 0x2329 || c == 0x232A ||
            (c >= 0x2E80 && c <= 0xA4CF && c != 0x303F) ||
            (c >= 0xAC00 && c <= 0xD7A3) ||
            (c >= 0xF900 && c <= 0xFAFF) ||
            (c >= 0xFE10 && c <= 0xFE19) ||
            (c >= 0xFE30 && c <= 0xFE6F) ||
            (c >= 0xFF00 && c <= 0xFF60) ||
            (c >= 0xFFE0 && c <= 0xFFE6) ||
            (c >= 0x20000 && c <= 0x3FFFD)));
}//判断宽字符，给DrawWText计算光标横向位移

int IsOnSnake(int x, int y)
{
    for (int i = 0; i < len; i++)
        if (snakeX[i] == x && snakeY[i] == y)
            return 1;
    return 0;
}//判断有没有被蛇占位置

int HeadHitsBody(void)
{
    for (int i = 1; i < len; i++)
        if (snakeX[0] == snakeX[i] && snakeY[0] == snakeY[i])
            return 1;
    return 0;
}//判断蛇头碰到身体没有

void SpawnFood(void)
{
    int emptyX[MAP_FREE_MAX], emptyY[MAP_FREE_MAX], n = 0;
    for (int y = GAME_TOP + 1; y < GAME_BOTTOM; y++)
        for (int x = GAME_LEFT + 1; x < GAME_RIGHT; x++)
            if (!IsOnSnake(x, y))
            {
                emptyX[n] = x;
                emptyY[n] = y;
                n++;
            }

    if (n == 0)//格子满了
    {
        foodX = -1;
        foodY = -1;
        return;
    }
    int k = rand() % n;
    foodX = emptyX[k];
    foodY = emptyY[k];
}//创建食物，防止生成在蛇身上
void HideCursor(void)
{
    CONSOLE_CURSOR_INFO info;
    info.dwSize = 1;
    info.bVisible = FALSE;//这一步隐藏的
    SetConsoleCursorInfo(hOut, &info);//把设置交给控制台
}//隐藏光标

void SetConsoleSize(void)
{
    SMALL_RECT smallRect;
    smallRect.Left = 0; smallRect.Top = 0;
    smallRect.Right = 1; smallRect.Bottom = 1;
    SetConsoleWindowInfo(hOut, TRUE, &smallRect);//先把窗口缩小，这行代码设置当前可见窗口
//先把窗口缩小到比缓冲区小，防止报错
    COORD bufSize = { WIDTH + 10, HEIGHT + 5 };
    SetConsoleScreenBufferSize(hOut, bufSize);
//设置缓冲区的高与宽
    SMALL_RECT winRect;
    winRect.Left = 0; winRect.Top = 0;
    winRect.Right = WIDTH + 8;
    winRect.Bottom = HEIGHT + 3;
    SetConsoleWindowInfo(hOut, TRUE, &winRect);
}//再把可见窗口拉到目标尺寸

void ClearBuffer(WORD color)
{
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++)
        {
            buffer[y][x].Char.UnicodeChar = L' ';//清空画面
            buffer[y][x].Attributes = color;//定义颜色属性
        }
}

void DrawPixel(int x, int y, wchar_t c/*代表宽字符*/, WORD color)
{
    if (x >= 0 && x < WIDTH && y >= 0 && y < HEIGHT)
    {
        buffer[y][x].Char.UnicodeChar = c;
        buffer[y][x].Attributes = color;
    }
}

void DrawWText(int startX, int y, const wchar_t *str, WORD color)
{
    int x = startX;//定义起点坐标
    for (int i = 0; str[i] != L'\0'; i++)
    {
        DrawPixel(x, y, str[i], color);
        x += IsWideChar(str[i]) ? 2 : 1;
    }
}

void FlipBuffer(void)
{
    rect.Left = 0; rect.Top = 0;
    rect.Right = WIDTH - 1;
    rect.Bottom = HEIGHT - 1;//规定范围左上角到右下角
    WriteConsoleOutputW(hOut, buffer[0],//把 CHAR_INFO数组写到控制台
        (COORD){ WIDTH, HEIGHT },
        (COORD){ 0, 0 },
        &rect);
}//把在内存上的后台画布画在控制台上

void BeepEat(void)
{
    Beep(600, 80);//Beep(时长，Hz)
    Beep(800, 80);
}

void BeepLevelUp(void)
{
    Beep(520, 100);
    Beep(650, 100);
    Beep(780, 150);
}

void BeepPause(void)
{
    Beep(400, 120);
}

void BeepGameOver(void)
{
    Beep(350, 200);
    Beep(280, 300);
}

void BeepWin(void)
{
    Beep(500, 100);
    Beep(620, 100);
    Beep(740, 100);
    Beep(880, 180);
}

void BeepSelect(void)
{
    Beep(520, 60);
}

void DrawPauseOverlay(void)
{
    DrawWText(14, 10, L"==== PAUSED ====", FOREGROUND_RED | FOREGROUND_INTENSITY);
    DrawWText(12, 12, L"Press P To Continue", FOREGROUND_BLUE | FOREGROUND_INTENSITY);
    FlipBuffer();
}//暂停界面

void DrawGameOverScreen(void)
{
    ClearBuffer(BACKGROUND_WHITE);

    if (foodX == -1)
        DrawWText(13, 9, L"YOU WIN!", FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    else
        DrawWText(15, 9, L"GAME OVER", FOREGROUND_RED | FOREGROUND_INTENSITY);

    wchar_t info[80];
    swprintf(info, _countof(info), L"Score:%d  Level:%d  DIFF:%s",
             score, level, diffName[difficulty]);
    DrawWText(9, 12, info, FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    DrawWText(10, 15, L"Press Any Key To Exit(expect r)", FOREGROUND_BLUE | FOREGROUND_INTENSITY);
    DrawWText(10, 16, L"Press r Key To Start again", FOREGROUND_BLUE | FOREGROUND_INTENSITY);
    FlipBuffer();
}//结束画面

void DrawStatusBar(void)
{
    wchar_t status[80];
    swprintf(status, _countof(status), L"SCORE:%d  LEVEL:%d  DIFF:%s",
             score, level, diffName[difficulty]);//把变量填进格式里 例：SCORE：120
    DrawWText(2, STATUS_LINE, status, FOREGROUND_RED | FOREGROUND_INTENSITY);
}

void Draw(void)
{
    ClearBuffer(BACKGROUND_WHITE);
    DrawStatusBar();

    for (int x = 0; x < WIDTH; x++)
    {
        DrawPixel(x, GAME_TOP, WALL, BACKGROUND_DARKBLUE | FOREGROUND_WHITE);
        DrawPixel(x, GAME_BOTTOM, WALL, BACKGROUND_DARKBLUE | FOREGROUND_WHITE);
    }
    for (int y = GAME_TOP; y < HEIGHT; y++)
    {
        DrawPixel(GAME_LEFT, y, WALL, BACKGROUND_DARKBLUE | FOREGROUND_WHITE);
        DrawPixel(GAME_RIGHT, y, WALL, BACKGROUND_DARKBLUE | FOREGROUND_WHITE);
    }//打印墙

    DrawPixel(foodX, foodY, FOOD, FOREGROUND_RED | FOREGROUND_INTENSITY);//打印食物

    for (int i = len - 1; i >= 0; i--)
    {
        if (i == 0)
            DrawPixel(snakeX[i], snakeY[i], SNAKE_HEAD, FOREGROUND_GREEN | FOREGROUND_INTENSITY);
        else
            DrawPixel(snakeX[i], snakeY[i], SNAKE_BODY, FOREGROUND_GREEN);
    }//画蛇
    FlipBuffer();
}

int ShowStartMenu(void)//开始菜单
{
    int menuIndex = DIFF_NORMAL;
    int confirmed = 0;

    SetConsoleSize();
    HideCursor();

    while (!confirmed)
    {
        ClearBuffer(BACKGROUND_WHITE);
        DrawWText(11, 4, L"==== SNAKE GAME ====", FOREGROUND_RED | FOREGROUND_INTENSITY);
        DrawWText(11,  7, L"SELECT DIFFICULTY:", FOREGROUND_BLUE | FOREGROUND_INTENSITY);

        for (int i = 0; i < DIFF_COUNT; i++)
        {
            wchar_t line[32];
            WORD attr;
            if (i == menuIndex)
            {
                swprintf(line, _countof(line), L"  > %s  ", diffName[i]);
                attr = BACKGROUND_RED | FOREGROUND_WHITE;   /* 选中项高亮 */
            }
            else
            {
                swprintf(line, _countof(line), L"    %s  ", diffName[i]);
                attr = FOREGROUND_BLUE;
            }
            DrawWText(14, 9 + i, line, attr);
        }

        DrawWText(6, 14, L"UP/DOWN or W/S or 1/2/3 = select", FOREGROUND_GREEN);
        DrawWText(6, 15, L"ENTER = start game    ESC = quit", FOREGROUND_GREEN);
        FlipBuffer();

        while (!_kbhit())//判断有没有键盘输入
            Sleep(60);

        int key = _getch();
        if (key == 224 || key == 0)//用箭头操控，输入箭头会传入两个值
        {
            key = _getch();
            if (key == 72)                        /* 上 */
            {
                menuIndex = (menuIndex + DIFF_COUNT - 1) % DIFF_COUNT;
                BeepSelect();
            }
            else if (key == 80)                   /* 下 */
            {
                menuIndex = (menuIndex + 1) % DIFF_COUNT;
                BeepSelect();
            }
        }
        else if (key == 'w' || key == 'W')
        {
            menuIndex = (menuIndex + DIFF_COUNT - 1) % DIFF_COUNT;
            BeepSelect();
        }
        else if (key == 's' || key == 'S')
        {
            menuIndex = (menuIndex + 1) % DIFF_COUNT;
            BeepSelect();
        }
        else if (key == '1') { menuIndex = DIFF_EASY;   BeepSelect(); }
        else if (key == '2') { menuIndex = DIFF_NORMAL; BeepSelect(); }
        else if (key == '3') { menuIndex = DIFF_HARD;   BeepSelect(); }
        else if (key == 13)                       /* 回车确认 */
        {
            difficulty = (DiffLevel)menuIndex;
            confirmed = 1;
        }
        else if (key == 27)                       /* ESC 退出 */
        {
            return 0;
        }
    }
    return 1;
}

void InitGame(void)//初始化游戏
{
    len = 3;
    dirX = 1;//表示左右
    dirY = 0;//表示上下
    score = 0;
    level = 1;
    speed = speedInit[difficulty];
    isPause = 0;
    isGameOver = 0;

    snakeX[0] = 20; snakeY[0] = 12;
    snakeX[1] = 19; snakeY[1] = 12;
    snakeX[2] = 18; snakeY[2] = 12;

    SpawnFood();
}

void HandleKey(void)//游戏的键盘操作
{
    if (isGameOver) return;
    if (_kbhit())
    {
        int key = _getch();
        if (key == 224 || key == 0)
        {
            key = _getch();
            if (!isPause)
            {
                if (key == 72 && dirY != 1)       { dirX = 0;  dirY = -1; }
                else if (key == 80 && dirY != -1) { dirX = 0;  dirY = 1;  }
                else if (key == 75 && dirX != 1)  { dirX = -1; dirY = 0;  }
                else if (key == 77 && dirX != -1) { dirX = 1;  dirY = 0;  }
            }
        }
        else if (key == 'p' || key == 'P')
        {
            isPause = !isPause;
            BeepPause();
            if (isPause)
            {
                Draw();
                DrawPauseOverlay();
            }
        }
        else if (key == 'w' || key == 'W')
        {
            if (!isPause && dirY != 1/*控制反向*/) { dirX = 0; dirY = -1; }
        }
        else if (key == 's' || key == 'S')
        {
            if (!isPause && dirY != -1) { dirX = 0; dirY = 1; }
        }
        else if (key == 'a' || key == 'A')
        {
            if (!isPause && dirX != 1) { dirX = -1; dirY = 0; }
        }
        else if (key == 'd' || key == 'D')
        {
            if (!isPause && dirX != -1) { dirX = 1; dirY = 0; }
        }
        else if (key == 27)
        {
            GameOver();
        }
    }
}

void GameOver(void)
{
    if (isGameOver) return;
    isGameOver = 1;

    if (foodX == -1)
        BeepWin();
    else
        BeepGameOver();

    DrawGameOverScreen();
}

void Update(void)//升级撞墙咬到自己吃到食物
{
    if (isPause || isGameOver) return;

    int tailX = snakeX[len - 1];
    int tailY = snakeY[len - 1];

    for (int i = len - 1; i > 0; i--)
    {
        snakeX[i] = snakeX[i - 1];
        snakeY[i] = snakeY[i - 1];
    }

    snakeX[0] += dirX;
    snakeY[0] += dirY;

    if (snakeX[0] <= GAME_LEFT || snakeX[0] >= GAME_RIGHT ||
        snakeY[0] <= GAME_TOP  || snakeY[0] >= GAME_BOTTOM)
    {
        GameOver();
        return;
    }


    if (HeadHitsBody())
    {
        GameOver();
        return;
    }


    if (foodX >= 0 && snakeX[0] == foodX && snakeY[0] == foodY)
    {
        len++;
        snakeX[len - 1] = tailX;
        snakeY[len - 1] = tailY;
        score += 10;
        BeepEat();
        SpawnFood();

        if (score % 50 == 0)
        {
            level++;
            speed -= speedStep[difficulty];
            if (speed < speedMin[difficulty])
                speed = speedMin[difficulty];
            BeepLevelUp();
        }
    }
}

int main(void)
{
    srand((unsigned int)time(NULL));

    hOut = GetStdHandle(STD_OUTPUT_HANDLE);//拿到控制台句柄
    if (hOut == NULL || hOut == INVALID_HANDLE_VALUE)
    {
        wprintf(L"loss\n");
        return 1;
    }

    if (!ShowStartMenu())
        return 0;


    for(;;)
    {
        if (!ShowStartMenu())
        return 0;
        InitGame();
        while (!isGameOver)
        {
            HandleKey();
            if (isGameOver) break;

            if (isPause)
            {
                Sleep(50);//降低cpu占用
                continue;
            }

            Update();
            if (isGameOver) break;

            Draw();
            Sleep(speed);
        }
        while (!_kbhit())
        {
            Sleep(100);
        }
        int lkey=_getch();
        if(lkey=='r'||lkey=='R')
        {
            isGameOver=0;
            continue;
        }
        if(lkey==224||lkey==0)
        {
            (void)_getch();
        }
        else
        {
            while(_kbhit())
            {
                (void)_getch();
            }
            break;
        }
    }

    return 0;
}
