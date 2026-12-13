// Arrows and bolts in flight: what they hit, and the fire they carry.

#include "game/play.hpp"

#include <algorithm>
#include <cmath>

namespace brick_and_mortal {

void UpdateProjectiles(Game &game, float seconds)
{
    for (Projectile &projectile : game.projectiles) {
        projectile.life -= seconds;
        projectile.position += projectile.velocity * seconds;
        // A fire arrow sheds embers as it flies.
        if (projectile.fire && game.random.Chance(Clamp(seconds * 60.0f, 0.0f, 1.0f)))
            AddParticle(game, projectile.position, projectile.velocity * 0.05f + Vector3{0.0f, 0.8f, 0.0f}, 1.0f, game.random.Between(0.4f, 0.75f), 0.1f,
                        0.3f, 0.22f, -1.0f, true);
        if (IsBlockedAt(game.world, projectile.position.x, projectile.position.z) && !IsLavaCell(game.world, static_cast<int>(projectile.position.x),
                                                                                                    static_cast<int>(projectile.position.z))) {
            projectile.life = 0.0f;
            Burst(game, projectile.position, 4, 0.6f, 0.5f, 0.4f, 1.5f, false, 0.08f);
            PlaySoundAt(game, Sound::ARROW_HIT, projectile.position, 0.5f);
            continue;
        }
        if (projectile.fromPlayer) {
            for (size_t index = 0; index < game.enemies.size(); index++) {
                const Enemy &enemy = game.enemies[index];
                if (enemy.state == EnemyState::DYING)
                    continue;
                const EnemyStats &stats = StatsOf(enemy.kind);
                if (DistanceXZ(enemy.position, projectile.position) < stats.radius + 0.25f) {
                    DamageEnemy(game, index, projectile.damage, projectile.velocity, 4.0f, false);
                    if (projectile.fire)
                        IgniteEnemy(game, index, FIRE_ARROW_BURN_SECONDS);
                    projectile.life = 0.0f;
                    break;
                }
            }
        } else if (game.player.alive && DistanceXZ(game.player.position, projectile.position) < PLAYER_RADIUS + 0.2f) {
            if (game.player.invulnerable <= 0.0f) {
                DamagePlayer(game, projectile.damage, projectile.position - projectile.velocity, 4.0f);
                projectile.life = 0.0f;
            }
        }
    }
    std::erase_if(game.projectiles, [](const Projectile &projectile) {
        return projectile.life <= 0.0f;
    });
    // The Ember King's bombs: an arc to the floor, a spitting fuse, the burst.
    for (Bomb &bomb : game.bombs) {
        bomb.age += seconds;
        float t = Clamp(bomb.age / bomb.flight, 0.0f, 1.0f);
        bomb.position = bomb.from + (bomb.target - bomb.from) * t + Vector3{0.0f, std::sin(t * PI) * 3.0f + 0.3f * (1.0f - t), 0.0f};
        if (game.random.Chance(Clamp(seconds * 30.0f, 0.0f, 1.0f)))
            AddParticle(game, bomb.position + Vector3{0.0f, 0.35f, 0.0f}, {game.random.Between(-1.0f, 1.0f), 2.0f, game.random.Between(-1.0f, 1.0f)}, 1.0f, 0.8f,
                        0.3f, 0.25f, 0.14f, 6.0f, true);
        if (bomb.age >= bomb.fuse) {
            ExplodeAt(game, bomb.target, BOMB_RADIUS, EnemyDamage(game, EnemyKind::EMBER_KING) * 0.8f, 20.0f, game.enemies.size());
            bomb.age = -1000.0f;
        }
    }
    std::erase_if(game.bombs, [](const Bomb &bomb) {
        return bomb.age < -100.0f;
    });
}

}  // namespace brick_and_mortal
