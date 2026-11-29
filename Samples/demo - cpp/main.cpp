/*
** Jo Sega Saturn Engine
** Copyright (c) 2012-2026, Johannes Fetz (johannesfetz@gmail.com)
** All rights reserved.
**
** Redistribution and use in source and binary forms, with or without
** modification, are permitted provided that the following conditions are met:
**     * Redistributions of source code must retain the above copyright
**       notice, this list of conditions and the following disclaimer.
**     * Redistributions in binary form must reproduce the above copyright
**       notice, this list of conditions and the following disclaimer in the
**       documentation and/or other materials provided with the distribution.
**     * Neither the name of the Johannes Fetz nor the
**       names of its contributors may be used to endorse or promote products
**       derived from this software without specific prior written permission.
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
** ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
** WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
** DISCLAIMED. IN NO EVENT SHALL Johannes Fetz BE LIABLE FOR ANY
** DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
** (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
** LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
** ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
** (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
** SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

/*
** A game in C++: SRCS=main.cpp in the makefile. Classes, virtual functions and new (on jo_malloc())
*/

#include <jo/jo.h>

namespace
{
    constexpr int           SHAPE_COUNT = 6;
    constexpr int           SQUARE_SIZE = 16;
    constexpr int           BAR_WIDTH = 40;
    constexpr int           BAR_HEIGHT = 8;
    constexpr int           MAX_SPEED = 3;
    constexpr int           DEPTH = 500;

    class Shape
    {
    public:
        Shape(int width, int height, jo_color shape_color)
            : x(JO_TV_WIDTH / 2), y(JO_TV_HEIGHT / 2), w(width), h(height), color(shape_color),
              speed_x(jo_random(MAX_SPEED)), speed_y(jo_random(MAX_SPEED)) {}
        virtual ~Shape() {}

        void            move()
        {
            x += speed_x;
            y += speed_y;
            if (x < 0 || x > JO_TV_WIDTH - w)
                speed_x = -speed_x;
            if (y < 0 || y > JO_TV_HEIGHT - h)
                speed_y = -speed_y;
        }

        virtual void    draw() const = 0;

    protected:
        int             x;
        int             y;
        int             w;
        int             h;
        jo_color        color;

    private:
        int             speed_x;
        int             speed_y;
    };

    class Square : public Shape
    {
    public:
        Square() : Shape(SQUARE_SIZE, SQUARE_SIZE, JO_COLOR_Yellow) {}

        void            draw() const override
        {
            jo_sprite_draw_rectangle(x, y, w, h, color, DEPTH);
        }
    };

    class Bar : public Shape
    {
    public:
        Bar() : Shape(BAR_WIDTH, BAR_HEIGHT, JO_COLOR_Cyan) {}

        void            draw() const override
        {
            jo_sprite_draw_rectangle(x, y, w, h, color, DEPTH);
        }
    };

    Shape                   *shapes[SHAPE_COUNT];

    void                    draw()
    {
        for (Shape *shape : shapes)
        {
            shape->move();
            shape->draw();
        }
    }
}

void                        jo_main(void)
{
    jo_core_init(JO_COLOR_DarkBlue);
    for (int i = 0; i < SHAPE_COUNT; ++i)
    {
        if (i & 1)
            shapes[i] = new Bar();
        else
            shapes[i] = new Square();
    }
    jo_core_add_callback(draw);
    jo_core_run();
}

/*
** END OF FILE
*/
