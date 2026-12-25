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

// Turns around the x axis, then around y, then around z, as the game's function at 0x21AA24 does.
inline Matrix Turn(const float (&angles)[3]) {
    const float sineX = std::sin(angles[0]), cosineX = std::cos(angles[0]);
    const float sineY = std::sin(angles[1]), cosineY = std::cos(angles[1]);
    const float sineZ = std::sin(angles[2]), cosineZ = std::cos(angles[2]);
    return {{{cosineZ * cosineY, cosineZ * sineY * sineX - sineZ * cosineX,
              cosineZ * sineY * cosineX + sineZ * sineX, 0},
             {sineZ * cosineY, sineZ * sineY * sineX + cosineZ * cosineX,
              sineZ * sineY * cosineX - cosineZ * sineX, 0},
             {-sineY, cosineY * sineX, cosineY * cosineX, 0}}};
}

// The way back from where a matrix puts something. There is none from one that makes everything flat, which gives back
// the matrix that changes nothing.
inline Matrix Invert(const Matrix& matrix) {
    const auto& [x, y, z] = matrix.rows;
    // Each row is at right angles to two of the columns.
    Matrix result = {{{y[1] * z[2] - y[2] * z[1], x[2] * z[1] - x[1] * z[2], x[1] * y[2] - x[2] * y[1], 0},
                      {y[2] * z[0] - y[0] * z[2], x[0] * z[2] - x[2] * z[0], x[2] * y[0] - x[0] * y[2], 0},
                      {y[0] * z[1] - y[1] * z[0], x[1] * z[0] - x[0] * z[1], x[0] * y[1] - x[1] * y[0], 0}}};
    const float size = x[0] * result.rows[0][0] + x[1] * result.rows[1][0] + x[2] * result.rows[2][0];
    if (size == 0) {
        return {};
    }
    for (auto& row : result.rows) {
        for (int i = 0; i < 3; i++) {
            row[i] /= size;
            row[3] -= row[i] * matrix.rows[i][3];
        }
    }
    return result;
}

// Turns what is below to the side the direction leads to, the short way around. That must not be straight up.
inline Matrix TurnDownTo(const float (&direction)[3]) {
    const float length = std::hypot(direction[0], direction[1], direction[2]);
    const float x = direction[0] / length;
    const float y = direction[1] / length;
    const float z = direction[2] / length;
    const float share = 1 / (1 - y);
    return {{{1 - share * x * x, -x, -share * x * z, 0}, {x, -y, z, 0}, {-share * x * z, -z, 1 - share * z * z, 0}}};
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
