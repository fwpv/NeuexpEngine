#pragma once

namespace Vitrage
{
// Опорная система координат мира и интерфейса. Камера вписывает её в окно,
// поэтому поле и HUD сохраняют взаимное расположение при любом размере окна.
constexpr float ReferenceWidth = 1280;
constexpr float ReferenceHeight = 720;

constexpr float FieldLeft = 240;
constexpr float FieldTop = 90;
constexpr float FieldRight = 1040;
constexpr float FieldBottom = 690;

// Внутренняя область, ограниченная стенами поля.
constexpr float InteriorLeft = 260;
constexpr float InteriorRight = 1020;
constexpr float InteriorTop = 110;
constexpr float InteriorBottom = 670;

constexpr float BlockCellWidth = 60;
constexpr float BlockCellHeight = 30;
constexpr float BlockWidth = 56;
constexpr float BlockHeight = 26;
constexpr float BlockGridLeft = 280;
constexpr float BlockGridTop = 118;

constexpr float PaddleY = 648;
constexpr float PaddleBaseWidth = 118;
constexpr float PaddleHeight = 16;
constexpr float PaddleWideScale = 1.5F;

constexpr float BallRadius = 7;
constexpr float ExplosionRadius = 88;
}
