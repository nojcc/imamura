// Matrices of three rows, for moving, turning and scaling, and the projection, which needs four.
#pragma once

#include <cmath>

namespace Models {

struct Matrix {
    float rows[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
};

// What the second does, and then the first
inline Matrix operator*(const Matrix& first, const Matrix& second) {
    Matrix result;
    for (int row = 0; row < 3; row++) {
        for (int column = 0; column < 4; column++) {
            result.rows[row][column] = column == 3 ? first.rows[row][3] : 0;
            for (int i = 0; i < 3; i++) {
                result.rows[row][column] += first.rows[row][i] * second.rows[i][column];
            }
        }
    }
    return result;
}

inline Matrix Move(float x, float y, float z) {
    return {{{1, 0, 0, x}, {0, 1, 0, y}, {0, 0, 1, z}}};
}

inline Matrix Scale(float x, float y, float z) {
    return {{{x, 0, 0, 0}, {0, y, 0, 0}, {0, 0, z, 0}}};
}

// Turns what is at the front, which is toward the viewer, to the right.
inline Matrix TurnRight(float angle) {
    return {{{std::cos(angle), 0, std::sin(angle), 0}, {0, 1, 0, 0}, {-std::sin(angle), 0, std::cos(angle), 0}}};
}

// Turns what is at the front up.
inline Matrix TurnUp(float angle) {
    return {{{1, 0, 0, 0}, {0, std::cos(angle), std::sin(angle), 0}, {0, -std::sin(angle), std::cos(angle), 0}}};
}

} // namespace Models
