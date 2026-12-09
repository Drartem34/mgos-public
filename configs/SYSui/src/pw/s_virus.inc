    // ---- вірус: модель Грінберга–Гастінгса. 0 — здорова, 1..2 — заразна, 3..K — імунітет ----
    // Кільця мають розходитися рівно і не накладатися: зараження майже гарантоване (8 сусідів, діагональ слабша —
    // фронти круглі, без розривів, з яких ростуть спіралі), довгий імунітет лишає темний слід, нові спалахи —
    // рідко і лише на «спокійній» ділянці.
    static constexpr int VK = 34;
    bool virus_calm(int cols, int rows, int x, int y, int r) const {
        for (int dy = -r; dy <= r; dy += 2)
            for (int dx = -r; dx <= r; dx += 2) {
                int nx = x + dx, ny = y + dy;
                if (nx >= 0 && ny >= 0 && nx < cols && ny < rows && cells[ny * cols + nx]) return false;
            }
        return true;
    }
    void virus_seed(int cols, int rows, int n) {
        for (int i = 0, tries = 0; i < n && tries < 40; tries++) {
            int x = rnd() % cols, y = rnd() % rows;
            if (!virus_calm(cols, rows, x, y, std::max(6, rows / 8))) continue;
            cells[y * cols + x] = 1; i++;
        }
    }
    void virus_step(int cols, int rows) {
        int infected = 0;
        for (int y = 0; y < rows; y++)
            for (int x = 0; x < cols; x++) {
                uint8_t c = cells[y * cols + x], o = 0;
                if (c > 0) o = c + 1 > VK ? 0 : c + 1;
                else {
                    double w = 0;
                    for (int dy = -1; dy <= 1; dy++)
                        for (int dx = -1; dx <= 1; dx++) {
                            if (!dx && !dy) continue;
                            int nx = x + dx, ny = y + dy;
                            if (nx < 0 || ny < 0 || nx >= cols || ny >= rows) continue;
                            uint8_t q = cells[ny * cols + nx];
                            if (q >= 1 && q <= 2) w += (dx && dy) ? 0.22 : 0.4;   // < 1 — фронт трохи «живий» і круглий, не восьмикутник
                        }
                    if (w > 0 && rndf() < w) o = 1;
                }
                if (o >= 1 && o <= 2) infected++;
                cells2[y * cols + x] = o;
            }
        cells.swap(cells2);
        if (infected == 0) virus_seed(cols, rows, 1 + (rnd() & 1));     // епідемія згасла — новий спалах
        else if (rndf() < 0.03) virus_seed(cols, rows, 1);             // ~раз на 3 с — нове кільце (лише на спокійній ділянці)
    }

