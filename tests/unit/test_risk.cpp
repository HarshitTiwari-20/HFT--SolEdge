#include "hft/risk/risk_engine.hpp"

int test_risk() {
  hft::RiskConfig cfg;
  cfg.max_position = hft::qty_from_double(10);
  cfg.max_order_notional = 1000;
  cfg.daily_loss_limit = 100;
  hft::RiskEngine risk(cfg);

  hft::Position pos;
  pos.qty = 0;
  hft::OrderRequest req;
  req.side = hft::Side::Buy;
  req.type = hft::OrderType::Limit;
  req.price = hft::price_from_double(100);
  req.qty = hft::qty_from_double(5);

  auto d = risk.check_order(req, pos, req.price, 0);
  if (!d.allow) return 1;

  req.qty = hft::qty_from_double(20);
  d = risk.check_order(req, pos, req.price, 0);
  if (d.allow) return 2;

  risk.kill("test");
  if (!risk.is_killed()) return 3;
  d = risk.check_order(req, pos, req.price, 0);
  if (d.allow) return 4;

  risk.reset_kill();
  if (risk.is_killed()) return 5;
  return 0;
}
