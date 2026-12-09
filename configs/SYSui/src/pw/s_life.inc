    // ---- «Життя»: біт 7 — жива, нижні біти — вік (живої) або згасання сліду (мертвої) ----
    void life_seed(int cols, int rows, double dens) {
        for (auto& c : cells) if (!(c & 0x80) && rndf() < dens) c = 0x80;
    }
    void life_step(int cols, int rows) {
        int alive = 0;
        for (int y = 0; y < rows; y++)
            for (int x = 0; x < cols; x++) {
                int n = 0;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        if (!dx && !dy) continue;
                        int nx = (x + dx + cols) % cols, ny = (y + dy + rows) % rows;   // тор — без «стін»
                        n += cells[ny * cols + nx] >> 7;
                    }
                uint8_t c = cells[y * cols + x], o;
                bool live = c & 0x80;
                if (live && (n == 2 || n == 3)) o = 0x80 | std::min(0x7F, (c & 0x7F) + 1);
                else if (!live && n == 3) o = 0x80;
                else o = live ? 6 : (c > 0 ? c - 1 : 0);   // помер — слід згасає за 6 кроків
                if (o & 0x80) alive++;
                cells2[y * cols + x] = o;
            }
        cells.swap(cells2);
        if (alive < cols * rows / 25) life_seed(cols, rows, 0.12);
        else if (rndf() < 0.05) { int x = rnd() % cols, y = rnd() % rows;   // «мутація» — не дає застигнути
            for (int k = 0; k < 5; k++) cells[((y + k / 3) % rows) * cols + (x + k % 3) % cols] = (rnd() & 1) ? 0x80 : 0; }
    }

    void cells_advance(int cols, int rows, double rate) {
        bool reset = cells_style != style || (int)cells.size() != cols * rows || t < last_t;
        last_t = t;
        if (reset) {
            cells.assign(cols * rows, 0); cells2.assign(cols * rows, 0);
            cells_style = style;
            rng ^= (uint32_t)(t * 1000) + 0x51ED27u;
            if (style == "virus") virus_seed(cols, rows, 3); else life_seed(cols, rows, 0.3);
            step_done = (long)(t * rate);
            return;
        }
        long want = (long)(t * rate);
        for (int i = 0; i < 4 && step_done < want; i++, step_done++)   // не більше 4 кроків за кадр
            style == "virus" ? virus_step(cols, rows) : life_step(cols, rows);
        step_done = want;
    }

