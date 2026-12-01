package E0310_import_shadows_package

import "packages/car"

main :: proc() Int ->
    car := car.make()
    return car.speed
